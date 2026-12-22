// Path:     [INFERRED] beside DefaultBipodComp.h.
// Contents: [CHOSEN, not recovered] the bipod deploy state machine, its support probe and its tweak
// template.

#include "DefaultBipodComp.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <vector>
#include <sstream>
#include <string>

#include "../../IObject.h"
#include "../../IAnimatedBundle.h"
#include "../../IObjectTemplate.h"
#include "../../IPlayer.h"
#include "../../ISoldier.h"                             // SoldierPose
#include "../../IWeaponObject.h"
#include "../../../TempBipodLog.h"                      // [TEMP] bipod log
#include "../../../TempBipodLimitLog.h"                 // [TEMP] bipod limit log (own file)
#include "../../../IGame.h"                             // game->sendGameEventToAllPlaying
#include "../../../GameEvents/PlayerTearGassedEvent.h"  // carries the body pose to clients
#include "../../../../Animation/BoneAnimation/AnimationSystem.h"
#include "../../../../Animation/BoneAnimation/BoneManager.h"
#include "../../../../Animation/BoneAnimation/Skeleton.h"
#include "../../../../Core/Ids.h"
#include "../../../../Core/System.h"                    // WorldPref::getTickCount
#include "../../../../IO/Stream/IStream.h"
#include "../../../../Scene/Object/ObjectManager.h"     // intersectLine
#include "../../../../Scene/Object/ObjectPredicator.h"
#if !DEDICATED
#include "../../../../Scene/Object/PlayerManager.h"     // the local player, for the HUD hint
#include "../../../GameClient/BipodCrouchHold.h"        // crouch hold of a crouched bipod
#endif

namespace dice {
namespace hfe {
namespace world {

namespace {

// An update gap longer than this many ticks (half a second) drops the deploy state: the weapon was
// put away, or the soldier stopped taking input.
const int kStaleTicks = 15;

// The support probe, in metres. "Eye" is the soldier camera.
const float kMinViewLevel   = 0.3f;   // horizontal part of the view needed to probe
const float kOpeningLength  = 1.0f;   // clear space needed ahead of the eye
const int   kDistanceCount  = 4;
const float kDistances[kDistanceCount] = { 0.25f, 0.43f, 0.62f, 0.8f };   // without a foot
const int   kBallCount      = 3;
const float kBall[kBallCount] = { 0.0f, -0.1f, 0.1f };  // samples ahead of the foot, best first
const float kMinRadius      = 0.05f;  // limits of bipod.footRadius
const float kMaxRadius      = 0.5f;
const float kMaxHeight      = 0.6f;   // largest bipod.pivotHeight, up or down
const float kWidth          = 0.1f;   // side samples left and right
const float kCastDown       = 0.62f;  // how far under the eye a support may be
const float kMinBelowEye    = 0.1f;   // and how far under it must be at least
const float kMinNormalUp    = 0.8f;   // the surface must be roughly flat
const float kMuzzleLift     = 0.1f;
const float kMuzzleLength   = 0.5f;   // clear space needed ahead of the support
const float kStayLift       = 0.15f;
const float kStayCast       = 0.3f;
const float kMaxMove        = 0.2f;   // soldier movement that ends a deploy
const float kMaxPivot       = 1.0f;   // largest bipod.pivotDistance used
const float kPivotDistance  = 0.5f;   // template defaults
const float kPivotHeight    = -0.2f;
const float kFootRadius     = 0.25f;
const float kMaxPitchUp     = 30.0f;
const float kUndeployTime   = 0.3f;
const float kEyeClearance   = 0.1f;   // the shifted eye keeps this far from collision geometry
const float kBodyRayHeight  = 0.3f;   // lying body: height of the wall probe above the soldier origin
const unsigned int kMessageDeploying   = 64;    // animation messages; retail weapons use 1..32
const unsigned int kMessageDeployed    = 128;
const unsigned int kMessageUndeploying = 256;
const unsigned int kMessageDucked      = 512;
// Messages on the SOLDIER's animation system (round 8): prone, pushing at the arc edge. The soldier
// itself uses 1 and 4. A modder's MessageTrigger in AnimationSystem3p.inc reacts to them.
const unsigned int kMessageProneTurnLeft  = 1024;
const unsigned int kMessageProneTurnRight = 2048;
const float kDuckYawArc     = 45.0f;  // duck: aim limits while behind the support
const float kDuckPitchArc   = 5.0f;
const int   kTurnPushTicks  = 8;      // turn: ticks pushing past the arc before the bipod lifts
const int   kTurnGapTicks   = 3;      // a pause longer than this restarts the push
const float kStillDegrees   = 0.5f;   // turn: yaw change per tick that counts as still
const float kStillTime      = 0.3f;   // turn: still this long, then redeploy
const float kAutoWindow     = 3.0f;   // turn: give up the redeploy after this long
const float kSnapMax        = 0.15f;
const float kEdgeStep       = 0.04f;  // sill snap: steps back from the support to find its near edge
const int   kEdgeSteps      = 15;     // so an edge is found at most 0.6 m back
const float kEdgeLift       = 0.06f;  // the surface may rise or fall this much per step
const float kEdgeInset      = 0.03f;  // the foot rests this far past the last step on the surface
const float kSillForward    = 0.35f;  // largest sill snap ahead or back
const float kSillUp         = 0.3f;   // largest sill snap up or down
const float kSnapBlendTime  = 0.3f;   // default bipod.snapTime
const float kGunFootForward = 0.40f;  // default bipod.gunFootForward (M249 bipod legs)
const float kLegFollowFree  = 45.0f;  // lockModel: the legs hold the deploy heading until the view is this far round
const float kLegHeight      = 0.25f;  // default bipod.legHeight (foot to hinge)
const float kGunFootDown    = 0.12f;  // default bipod.gunFootDown
// The stationary MG's "look around" bundle. A bundle stores its animations last-added first, so
// blend -1 is the sit animation and 1 the stand animation; the frames sweep the gunner around the
// gun as it turns.
const float kPoseAuto        = -2.0f;   // poseBlend, poseTurn: follow the aim
const float kPoseRetail      = -3.0f;   // poseBlend: the stationary MG's rule, pitch (+ height)
const float kPoseSitHeight   = -0.10f;  // default poseSitHeight (round 7; was -0.04)
const float kPoseStandHeight = 0.25f;   // default poseStandHeight (round 7; was 0.42)
const float kStdSoldierHeight = 1.80f;  // the soldier height the two heights above are for
const float kPoseTurnRange   = 50.0f;   // degrees of yaw for a whole side (us_bipod's yaw limit)
const float kMaxGunMove     = 0.9f;   // gun fit: a longer body move is not made
const int   kGunParts       = 8;      // weapon bones, the same cap the soldier draws
const int   kSettingsResend = 300;    // ticks between the server's repeats of the switches
const float kGroundGrace    = 0.25f;  // default openbf2.bipod.groundGrace
// The retail stationary MG's third-person animation system, played on a deployed soldier.
const char* const kPoseAnimation = "Objects/Weapons/Stationary/us_bipod/3p_us_bipod_animSys.inc";
const int   kFirstUpperBone = 11;     // 3p_setup.ske: 0..10 are the root and the legs
const int   kStateResend    = 10;     // ticks between the repeats of a turn or sill rest
const int   kStateExpire    = 30;     // ticks a client keeps them without a repeat
const int   kPoseResend     = 30;     // ticks between the server's repeats while deployed
const int   kPoseSendGap    = 6;      // soonest repeat for a moved eye
const int   kPoseExpire     = 75;     // ticks a client keeps an unrepeated pose
const float kPoseShiftStep  = 0.05f;  // eye movement worth an early repeat
const char* const kReadyIcon    = "Ingame/Bipod/bipod_ready.tga";
const char* const kDeployedIcon = "Ingame/Bipod/bipod_deployed.tga";
const int   kIconPosX       = 384;
const int   kIconPosY       = 380;
#if !DEDICATED
const int kHintTicks        = 6;      // ticks between the probes for the HUD hint
#endif

Vec3 makeVec(float x, float y, float z)
{
    Vec3 value;
    value.x = x;
    value.y = y;
    value.z = z;
    return value;
}

Vec3 offsetBy(const Vec3& at, const Vec3& direction, float length)
{
    return makeVec(at.x + direction.x * length, at.y + direction.y * length,
                   at.z + direction.z * length);
}

float wrapDegrees(float angle)
{
    angle = std::fmod(angle, 360.0f);
    if (angle > 180.0f)
        angle -= 360.0f;
    else if (angle < -180.0f)
        angle += 360.0f;
    return angle;
}

float clampTo(float value, float low, float high)
{
    return value < low ? low : value > high ? high : value;
}

// The bipod foot as seen from the eye: `distance` along the view and `height` along its up axis.
Vec3 footOffset(const Mat4& view, float distance, float height)
{
    return makeVec(view.m[8] * distance + view.m[4] * height,
                   view.m[9] * distance + view.m[5] * height,
                   view.m[10] * distance + view.m[6] * height);
}

// Keeps `offset + delta` between -below and +above. An aim already outside is not pulled back, only
// stopped from going further out.
void limitAxis(float offset, float below, float above, float& delta)
{
    const float low = offset < -below ? offset : -below;
    const float high = offset > above ? offset : above;
    // Only a clamped delta is written: (offset + delta) - offset would differ from delta by a
    // rounding error, and the turn feature reads any difference as a push past the arc.
    const float target = offset + delta;
    if (target < low)
        delta = low - offset;
    else if (target > high)
        delta = high - offset;
}

// One ray against the world: statics, vehicles and terrain, but no soldiers and not the owner.
bool castRay(IObject* soldier, const Vec3& from, const Vec3& direction, Vec3& point, Vec3& normal)
{
    RootObjectIgnorePredicator predicator(0x100u, soldier);
    IObject* hitObject = 0;
    point = makeVec(0.0f, 0.0f, 0.0f);
    normal = makeVec(0.0f, 0.0f, 0.0f);
    int hitPart = 0;
    return objectManager->intersectLine(hitObject, point, normal, hitPart, from, direction,
                                        &predicator, true, false, true, false,
                                        CID_SoldierTemplate);
}

bool isRayClear(IObject* soldier, const Vec3& from, const Vec3& direction)
{
    Vec3 point;
    Vec3 normal;
    return !castRay(soldier, from, direction, point, normal);
}

BipodExperimentalSettings g_bipodExperimental = { true, true, kSnapMax, false, true, true, true,
                                                   -1.0f, kGroundGrace, 1,
                                                   2, 1, kPoseRetail, kPoseAuto, 0.0f, 0.0f,
                                                   1, -1.0f, -1.0f, true,
                                                   kPoseSitHeight, kPoseStandHeight, false,
                                                   2, 0.10f, 0.10f, 0.05f, kStdSoldierHeight, 1.0f,
                                                   1, kTurnPushTicks, kStillTime, true,
                                                   1, 1.0f, false,
                                                   0.5f, 0.5f, 30.0f, 1.5f, -1.0f, -1.0f, -1.0f,
                                                   false, 0.0f, 0.0f, 0.0f, 0.0f, 0.10f,
                                                   0.30f, 12, true, true, -0.08f, true,
                                                   true, -2.0f, 0.0f, true, true,
                                                   true, 0.2f, false, false, false, true, true, true, true, false, 0.15f, 0.04f, 0.05f };

// The sit and stand gun heights for the configured soldier height.
float heightScale()
{
    const float height = g_bipodExperimental.soldierHeight;
    return height > 0.5f ? height / kStdSoldierHeight : 1.0f;
}

float sitHeight() { return g_bipodExperimental.poseSitHeight * heightScale(); }
float standHeight() { return g_bipodExperimental.poseStandHeight * heightScale(); }

// The switches as numbers, in the order the server sends them. crouchHold is the client's own.
const int kSettingCount = 72;

void packSettings(std::vector<float>& out)
{
    const BipodExperimentalSettings& s = g_bipodExperimental;
    const float values[kSettingCount] = {
        float(s.enabled), float(s.snap), s.snapMax, float(s.lock), float(s.duck),
        float(s.turnRedeploy), float(s.sillSnap), s.snapTime, s.groundGrace,
        float(s.stayDeployedAfterAds), float(s.pose), float(s.bodyFollow), s.poseBlend,
        s.poseTurn, s.poseOffsetY, s.poseOffsetZ, float(s.gunFit), s.gunFootForward,
        s.gunFootDown, float(s.stationaryThirdPerson), s.poseSitHeight, s.poseStandHeight,
        float(s.proneDrop), float(s.fitLimit), s.fitLiftMax, s.fitDropMax, s.fitSlack,
        s.soldierHeight, s.poseBlendCurve, float(s.deployCheck), float(s.turnPushTicks),
        s.turnStillTime, float(s.proneTurnAnim), s.proneTurnAnimSpeed,
        float(s.proneTurnAnimFlip), s.poseBlendPitchWeight, s.poseBlendHeightWeight,
        s.poseBlendPitchRange, s.poseBlendHeightRange, s.pitchUpLimit, s.pitchDownLimit,
        s.yawLimit, float(s.startLevel), s.pivotDistanceAdd, s.pivotHeightAdd,
        s.gunHeightStand, s.gunHeightCrouch, s.deployMargin, s.proneMoveMax,
        float(s.fitEase), float(s.armIk),
        float(s.sillRest), s.sillRestHeight, float(s.netTurn),
        float(s.coverAnim), s.coverBlend, s.coverOffsetY, float(s.turnAnimStand),
        float(s.turnAnimCrouch), float(s.clipGuard), s.clipGuardRadius,
        float(s.turnRedeployStand), float(s.turnRedeployCrouch), float(s.jumpSprintLifts),
        float(s.anchorFoot), float(s.springHold), float(s.openLegs1p), float(s.footLock1p),
        float(s.lockModel), s.lockSnapTime, s.lockEyeUp, s.lockEyeBack };
    out.assign(values, values + kSettingCount);
}

#if !DEDICATED
void unpackSetting(int index, float value)
{
    BipodExperimentalSettings& s = g_bipodExperimental;
    const bool on = value != 0.0f;
    const int number = static_cast<int>(value);
    switch (index)
    {
    case 0:  s.enabled = on; break;
    case 1:  s.snap = on; break;
    case 2:  s.snapMax = value; break;
    case 3:  s.lock = on; break;
    case 4:  s.duck = on; break;
    case 5:  s.turnRedeploy = on; break;
    case 6:  s.sillSnap = on; break;
    case 7:  s.snapTime = value; break;
    case 8:  s.groundGrace = value; break;
    case 9:  s.stayDeployedAfterAds = number; break;
    case 10: s.pose = number; break;
    case 11: s.bodyFollow = number; break;
    case 12: s.poseBlend = value; break;
    case 13: s.poseTurn = value; break;
    case 14: s.poseOffsetY = value; break;
    case 15: s.poseOffsetZ = value; break;
    case 16: s.gunFit = number; break;
    case 17: s.gunFootForward = value; break;
    case 18: s.gunFootDown = value; break;
    case 19: s.stationaryThirdPerson = on; break;
    case 20: s.poseSitHeight = value; break;
    case 21: s.poseStandHeight = value; break;
    case 22: s.proneDrop = on; break;
    case 23: s.fitLimit = number; break;
    case 24: s.fitLiftMax = value; break;
    case 25: s.fitDropMax = value; break;
    case 26: s.fitSlack = value; break;
    case 27: s.soldierHeight = value; break;
    case 28: s.poseBlendCurve = value; break;
    case 29: s.deployCheck = number; break;
    case 30: s.turnPushTicks = number; break;
    case 31: s.turnStillTime = value; break;
    case 32: s.proneTurnAnim = number; break;
    case 33: s.proneTurnAnimSpeed = value; break;
    case 34: s.proneTurnAnimFlip = on; break;
    case 35: s.poseBlendPitchWeight = value; break;
    case 36: s.poseBlendHeightWeight = value; break;
    case 37: s.poseBlendPitchRange = value; break;
    case 38: s.poseBlendHeightRange = value; break;
    case 39: s.pitchUpLimit = value; break;
    case 40: s.pitchDownLimit = value; break;
    case 41: s.yawLimit = value; break;
    case 42: s.startLevel = on; break;
    case 43: s.pivotDistanceAdd = value; break;
    case 44: s.pivotHeightAdd = value; break;
    case 45: s.gunHeightStand = value; break;
    case 46: s.gunHeightCrouch = value; break;
    case 47: s.deployMargin = value; break;
    case 48: s.proneMoveMax = value; break;
    case 49: s.fitEase = number; break;
    case 50: s.armIk = on; break;
    case 51: s.sillRest = on; break;
    case 52: s.sillRestHeight = value; break;
    case 53: s.netTurn = on; break;
    case 54: s.coverAnim = on; break;
    case 55: s.coverBlend = value; break;
    case 56: s.coverOffsetY = value; break;
    case 57: s.turnAnimStand = on; break;
    case 58: s.turnAnimCrouch = on; break;
    case 59: s.clipGuard = on; break;
    case 60: s.clipGuardRadius = value; break;
    case 61: s.turnRedeployStand = on; break;
    case 62: s.turnRedeployCrouch = on; break;
    case 63: s.jumpSprintLifts = on; break;
    case 64: s.anchorFoot = on; break;
    case 65: s.springHold = on; break;
    case 66: s.openLegs1p = on; break;
    case 67: s.footLock1p = on; break;
    case 68: s.lockModel = on; break;
    case 69: s.lockSnapTime = value; break;
    case 70: s.lockEyeUp = value; break;
    case 71: s.lockEyeBack = value; break;
    default: break;
    }
}
#endif

// Walks back from `rest` toward the eye along `forward` (level, unit length) until the surface ends.
// `edge` is the last point still on it. False when it goes on (open ground, a wide table).
bool findNearEdge(IObject* soldier, const Vec3& rest, const Vec3& forward, Vec3& edge)
{
    Vec3 last = rest;
    for (int i = 1; i <= kEdgeSteps; ++i)
    {
        const Vec3 at = offsetBy(rest, forward, -kEdgeStep * static_cast<float>(i));
        Vec3 point;
        Vec3 normal;
        if (!castRay(soldier, makeVec(at.x, last.y + kEdgeLift, at.z),
                     makeVec(0.0f, -2.0f * kEdgeLift, 0.0f), point, normal)
            || normal.y < kMinNormalUp)
        {
            edge = last;
            return true;
        }
        last = makeVec(at.x, point.y, at.z);
    }
    return false;
}

// A world point in the soldier frame (the inverse of toWorld for a frame without scale).
Vec3 toLocal(const Mat4& frame, const Vec3& world)
{
    const float x = world.x - frame.m[12];
    const float y = world.y - frame.m[13];
    const float z = world.z - frame.m[14];
    return makeVec(x * frame.m[0] + y * frame.m[1] + z * frame.m[2],
                   x * frame.m[4] + y * frame.m[5] + z * frame.m[6],
                   x * frame.m[8] + y * frame.m[9] + z * frame.m[10]);
}

// A point in the soldier frame placed in the world by the soldier's absolute transform.
Vec3 toWorld(const Mat4& frame, const Vec3& local)
{
    return makeVec(local.x * frame.m[0] + local.y * frame.m[4] + local.z * frame.m[8] + frame.m[12],
                   local.x * frame.m[1] + local.y * frame.m[5] + local.z * frame.m[9] + frame.m[13],
                   local.x * frame.m[2] + local.y * frame.m[6] + local.z * frame.m[10] + frame.m[14]);
}

template <typename T>
void writeSetting(std::ostringstream& script, const char* name, const T& value,
                  const T& defaultValue)
{
    if (value != defaultValue)
        script << "ObjectTemplate.bipod." << name << ' ' << value << std::endl;
}

// openbf2.bipod.stayDeployedAfterAds overrides every weapon's own value when it is 0 or 1.
bool staysDeployedAfterAds(const DefaultBipodCompTemplate& bipod)
{
    const int all = g_bipodExperimental.stayDeployedAfterAds;
    return all < 0 ? bipod.stayDeployedAfterAds : all != 0;
}

struct RemotePose
{
    Vec3 shift;
    int tick;
};

// By player id; filled on the client only.
std::map<int, RemotePose>& remotePoses()
{
    static std::map<int, RemotePose> poses;
    return poses;
}

struct RemoteState
{
    int turn;
    bool sillRest;
    int tick;
};

std::map<int, RemoteState>& remoteStates()
{
    static std::map<int, RemoteState> states;
    return states;
}

} // anonymous namespace

void setRemoteBipodPose(int playerId, float x, float y, float z)
{
    if (!(x < kBipodState))
    {
        RemoteState& state = remoteStates()[playerId];
        state.turn = y > 0.0f ? 1 : y < 0.0f ? -1 : 0;
        state.sillRest = z > 0.0f;
        state.tick = WorldPref::getTickCount();
        return;
    }
#if !DEDICATED
    if (x >= kBipodSetting)
    {
        const int index = static_cast<int>(x - kBipodSetting);
        std::vector<float> before;
        packSettings(before);
        if (index >= 0 && index < kSettingCount && before[index] != y)
        {
            tempbipod::serverSwitch(WorldPref::getTickCount(), index, before[index], y);
            unpackSetting(index, y);
        }
        return;
    }
#endif
    if (!(x < kBipodNotPosed))
    {
        tempbipod::remotePose(WorldPref::getTickCount(), playerId, false, 0.0f, 0.0f, 0.0f);
        remotePoses().erase(playerId);
        return;
    }
    const bool fresh = remotePoses().find(playerId) == remotePoses().end();
    RemotePose& pose = remotePoses()[playerId];
    pose.shift = makeVec(x, y, z);
    pose.tick = WorldPref::getTickCount();
    if (fresh)
        tempbipod::remotePose(pose.tick, playerId, true, x, y, z);
}

IWeaponBipodComp* findBipodComp(IObject* weapon)
{
    if (!weapon)
        return 0;
    return static_cast<IWeaponBipodComp*>(
        weapon->queryComponent(IID_IWeaponBipodComp, IID_IWeaponBipodComp));
}

IWeaponBipodComp* findDeployedBipodComp(IObject* weapon)
{
    IWeaponBipodComp* const bipod = findBipodComp(weapon);
    return bipod && bipod->isDeployed() ? bipod : 0;
}

DefaultBipodComp::DefaultBipodComp(const DefaultBipodCompTemplate* objectTemplate)
    : m_bipodTemplate(objectTemplate)
    , m_seen(false)
    , m_lastTick(0)
    , m_lastPose(0)
    , m_readyTime(0.0f)
    , m_deploying(false)
    , m_undeployLeft(0.0f)
    , m_animationMessage(0)
    , m_stateValid(false)
    , m_lastPressTick(0)
    , m_deployNoZoom(false)
    , m_ducked(false)
    , m_deployPose(0)
    , m_snap(0.0f)
    , m_snapForward(0.0f)
    , m_snapBlend(0.0f)
    , m_anchorEye(makeVec(0.0f, 0.0f, 0.0f))
    , m_anchorSet(false)
    , m_tempAnchorTick(0)
    , m_anchorWorld(makeVec(0.0f, 0.0f, 0.0f))
    , m_footPlan(makeVec(0.0f, 0.0f, 0.0f))
    , m_footTarget(makeVec(0.0f, 0.0f, 0.0f))
    , m_footError(makeVec(0.0f, 0.0f, 0.0f))
    , m_footTargetValid(false)
    , m_lockApplied(makeVec(0.0f, 0.0f, 0.0f))
    , m_visibleFoot(makeVec(0.0f, 0.0f, 0.0f))
    , m_lockWanted(makeVec(0.0f, 0.0f, 0.0f))
    , m_lockSeen(false)
    , m_legWeight(0.0f)
    , m_frame(Mat4::getIdentity())
    , m_lockCam(makeVec(0.0f, 0.0f, 0.0f))
    , m_lockFacing(0.0f)
    , m_lockCamValid(false)
    , m_lockEye(makeVec(0.0f, 0.0f, 0.0f))
    , m_bodyBlocked(false)
    , m_blockHit(false)
    , m_lockStops(0)
    , m_lockActive(false)
    , m_zoomBlend(1.0f)
    , m_zoomTerm(makeVec(0.0f, 0.0f, 0.0f))
    , m_lastFacing(0.0f)
    , m_hingeError3p(0.0f)
    , m_hingeError1p(0.0f)
    , m_clearScale(1.0f)
    , m_pushFirstTick(0)
    , m_pushLastTick(-1000)
    , m_pushSign(1.0f)
    , m_autoRedeploy(false)
    , m_autoTime(0.0f)
    , m_stillTime(0.0f)
    , m_lastAimYaw(0.0f)
    , m_deployed(false)
    , m_everDeployed(false)
    , m_canDeploy(false)
    , m_hintTick(0)
    , m_deployTick(0)
    , m_leaveTick(0)
    , m_baseYaw(0.0f)
    , m_basePitch(0.0f)
    , m_yawArc(0.0f)
    , m_pitchArc(0.0f)
    , m_pitchUp(0.0f)
    , m_soldierAt(makeVec(0.0f, 0.0f, 0.0f))
    , m_rest(makeVec(0.0f, 0.0f, 0.0f))
    , m_eyeShift(makeVec(0.0f, 0.0f, 0.0f))
    , m_releaseShift(makeVec(0.0f, 0.0f, 0.0f))
    , m_releaseTime(0.0f)
    , m_releaseLeft(0.0f)
    , m_airTime(0.0f)
    , m_tempBlocked(0)
    , m_poseSystem(0)
    , m_bodyOffset(makeVec(0.0f, 0.0f, 0.0f))
    , m_poseActive(false)
    , m_wasPosed(false)
    , m_turnSmooth(0.0f)
    , m_poseYaw(0.0f)
    , m_fitProne(false)
    , m_eyeBaseY(0.0f)
    , m_eyeBaseValid(false)
    , m_tempLimitTick(0)
    , m_tempPosed(false)
    , m_sillRest(false)
    , m_sentTurn(0)
    , m_sentSillRest(false)
    , m_sentStateTick(0)
    , m_sentPosed(false)
    , m_sentTick(0)
    , m_sentShift(makeVec(0.0f, 0.0f, 0.0f))
    , m_settingsTick(0)
    , m_fitActive(false)
    , m_fitLastApplyTick(-1000)
    , m_fitStartTick(0)
    , m_fadeShift(makeVec(0.0f, 0.0f, 0.0f))
    , m_fitGun(Mat4::getIdentity())
    , m_tempFitTick(0)
    , m_tempAnimTick(0)
{
    m_refCount = 1;
    m_object = 0;
    m_initObject = 0;
    m_lastState = BipodSoldierState();
}

DefaultBipodComp::~DefaultBipodComp()
{
    delete m_poseSystem;
}

void DefaultBipodComp::updateBodyPose(IObject* soldier, IPlayer* player, bool active, int pose,
                                      const Vec3& eye, float lookYaw, float lookPitch, float dt)
{
    m_poseActive = false;
    m_fitActive = false;
    m_bodyOffset = makeVec(0.0f, 0.0f, 0.0f);
    // The pose's camera height, for the look limit and the deploy check (also first person).
    m_eyeBaseY = eye.y;
    m_eyeBaseValid = true;

    bool posed = false;
    Vec3 shift = makeVec(0.0f, 0.0f, 0.0f);
    if (active && player)
    {
        const int now = WorldPref::getTickCount();
        if (m_deployed && isFresh(now))
        {
            // Ducked behind the support: the stationary gun's cover animation, no eye shift and
            // no gun fit (the animation carries the gun). coverAnim 0: the plain pose.
            posed = !m_ducked || g_bipodExperimental.coverAnim;
            if (posed && !m_ducked)
                shift = m_eyeShift;
        }
#if !DEDICATED
        else if (player != playerManager->getLocalHumanPlayer())
        {
            const std::map<int, RemotePose>::const_iterator it = remotePoses().find(player->getId());
            if (it != remotePoses().end() && now - it->second.tick >= 0
                && now - it->second.tick <= kPoseExpire)
            {
                posed = true;
                shift = it->second.shift;
            }
        }
#endif
    }

#if !DEDICATED
    // Another player's soldier: the server tells whether their gun rests without the bipod.
    if (player && player != playerManager->getLocalHumanPlayer() && !m_deployed)
    {
        const std::map<int, RemoteState>::const_iterator it = remoteStates().find(player->getId());
        const int age = it != remoteStates().end() ? WorldPref::getTickCount() - it->second.tick : -1;
        m_sillRest = age >= 0 && age <= kStateExpire && it->second.sillRest;
    }
#endif

    if (posed && !m_wasPosed)
        m_poseYaw = lookYaw;
    m_wasPosed = posed;

    const BipodExperimentalSettings& settings = g_bipodExperimental;
    if (posed && settings.bodyFollow > 0)
        m_bodyOffset = makeVec(shift.x, settings.bodyFollow > 1 ? shift.y : 0.0f, shift.z);

    // The gun on the aim line: the foot keeps its place ahead of and below the (shifted) eye, and
    // the gun's origin lies behind and above the foot.
    if (posed && !m_ducked && settings.gunFit > 0 && m_bipodTemplate->pivotDistance > 0.0f)
    {
        Mat4 pitchM = Mat4::getIdentity();
        setRotateXDeg(pitchM, lookPitch);
        Mat4 yawM = Mat4::getIdentity();
        setRotateYDeg(yawM, lookYaw);
        m_fitGun = Mat4::getIdentity();
        m_fitGun.rotMult(pitchM, yawM);
        const Vec3 foot = footOffset(
            m_fitGun, clampTo(pivotDistanceNow(), 0.0f, kMaxPivot),
            clampTo(pivotHeightNow(), -kMaxHeight, kMaxHeight));
        const float ahead = settings.gunFootForward >= 0.0f ? settings.gunFootForward
                                                           : m_bipodTemplate->gunFootForward;
        const float down = settings.gunFootDown >= 0.0f ? settings.gunFootDown
                                                        : m_bipodTemplate->gunFootDown;
        const Vec3 back = footOffset(m_fitGun, -ahead, down);
        // lockModel: the gun stays on the hinge when the sights are down; only the eye moved.
        const Vec3 held = lockOn() ? m_zoomTerm : makeVec(0.0f, 0.0f, 0.0f);
        m_fitGun.m[12] = eye.x + shift.x - held.x + foot.x + back.x;
        m_fitGun.m[13] = eye.y + shift.y - held.y + foot.y + back.y + (lockOn() ? 0.0f : gunHeightAdd(pose));
        m_fitGun.m[14] = eye.z + shift.z - held.z + foot.z + back.z;
        m_fitActive = true;
        m_fitProne = pose == SoldierPose_Prone;
    }

    anim::AnimationSystemTemplate* const animation = m_bipodTemplate->getPoseAnimation();
    // The trigger manager exists once the level load has read the script.
    const bool animate = posed && settings.pose > 0
        && (pose == SoldierPose_Stand || pose == SoldierPose_Crouch)
        && animation && animation->getTriggerManager();
    if (animate)
    {
        if (!m_poseSystem)
            m_poseSystem = animation->makeInstance();
        // The stand trigger: its two animations cover standing to kneeling. Ducked: the crouch
        // trigger, the stationary gun's cover animation that hides behind the support.
        const bool cover = m_ducked && m_deployed;
        m_poseSystem->setTriggerPose(static_cast<unsigned int>(cover ? SoldierPose_Crouch
                                                                     : SoldierPose_Stand));
        // The stationary gun's triggers read the "look": x blends sit to stand, y is the turn.
        float blend = settings.poseBlend;
        if (cover)
        {
            blend = settings.coverBlend < -1.5f
                ? clampTo(lookPitch / (settings.poseBlendPitchRange > 1.0f
                                           ? settings.poseBlendPitchRange : 30.0f), -1.0f, 1.0f)
                : clampTo(settings.coverBlend, -1.0f, 1.0f);
        }
        else if (blend < -2.5f)
        {
            // The stationary MG's own rule: its animation's look x is the gun pitch over the
            // pitch limits (+1 at the lowest, stand; -1 at the highest, sit). The height of the
            // support on top lets a low wall sit the soldier down at a level view.
            const float pitchTerm = clampTo(lookPitch / (settings.poseBlendPitchRange > 1.0f
                                                             ? settings.poseBlendPitchRange : 30.0f),
                                            -1.0f, 1.0f);
            float heightTerm = pose == SoldierPose_Stand ? 1.0f : -1.0f;
            const float halfRange = (standHeight() - sitHeight()) * 0.5f
                                    * (settings.poseBlendHeightRange > 0.1f
                                           ? settings.poseBlendHeightRange : 1.0f);
            if (m_fitActive && halfRange > 0.005f)
                heightTerm = clampTo((m_fitGun.m[13] - (standHeight() + sitHeight()) * 0.5f)
                                         / halfRange, -1.0f, 1.0f);
            blend = clampTo(settings.poseBlendPitchWeight * pitchTerm
                                + settings.poseBlendHeightWeight * heightTerm, -1.0f, 1.0f);
        }
        else if (blend < -1.0f)
        {
            // The animation whose gun height is the support's keeps the feet on the ground.
            const float range = standHeight() - sitHeight();
            if (m_fitActive && range > 0.01f)
            {
                blend = clampTo((m_fitGun.m[13] - sitHeight()) / range * 2.0f - 1.0f,
                                -1.0f, 1.0f);
                // A curve above 1 pushes the follow toward the two ends.
                if (settings.poseBlendCurve > 1.001f)
                {
                    const float magnitude = std::pow(std::fabs(blend), 1.0f / settings.poseBlendCurve);
                    blend = blend < 0.0f ? -magnitude : magnitude;
                }
            }
            else
                blend = pose == SoldierPose_Stand ? 1.0f : -1.0f;
        }
        float turn = settings.poseTurn;
        // The sideways shuffle of the legs follows the view yaw only where the switch allows it.
        const bool turnAllowed = cover ? false
            : pose == SoldierPose_Stand ? settings.turnAnimStand
            : pose == SoldierPose_Crouch ? settings.turnAnimCrouch : true;
        if (!turnAllowed)
            turn = 0.0f;
        else if (turn < -1.0f)
            turn = clampTo(wrapDegrees(lookYaw - m_poseYaw) / kPoseTurnRange, -1.0f, 1.0f);
        // The legs follow the look yaw through an ease, so a fast turn steps the legs instead of
        // moving the body in one tick. fitEase 0 switches the ease off.
        if (!turnAllowed || settings.fitEase <= 0)
            m_turnSmooth = turn;
        else
            m_turnSmooth += (turn - m_turnSmooth) * clampTo(dt * 8.0f, 0.0f, 1.0f);
        turn = m_turnSmooth;
        const Vec3 look = makeVec(blend, turn, 0.0f);
        m_poseSystem->setTriggerMovement(0.0f, makeVec(0.0f, 0.0f, 0.0f), 0.0f, look);
        m_poseSystem->update(soldier, dt);
        m_poseActive = true;
        const int tick = WorldPref::getTickCount();        // [TEMP] bipod animation log
        if (tick - m_tempAnimTick >= 60 || tick < m_tempAnimTick)
        {
            m_tempAnimTick = tick;
            tempbipod::poseAnim(tick, pose, blend, turn, m_fitActive ? m_fitGun.m[13] : 0.0f,
                                wrapDegrees(lookYaw - m_poseYaw));
        }
        m_bodyOffset.y += settings.poseOffsetY + (cover ? settings.coverOffsetY : 0.0f);
        m_bodyOffset.z += settings.poseOffsetZ;
    }
    else if (m_poseSystem)
        m_poseSystem->reset();

    if (posed != m_tempPosed)                               // [TEMP] bipod pose log
    {
        m_tempPosed = posed;
        tempbipod::bodyPose(WorldPref::getTickCount(), player ? player->getId() : -1, posed,
                            animate, animation && animation->getTriggerManager(), pose,
                            m_bodyOffset.x, m_bodyOffset.y, m_bodyOffset.z);
    }
}

void DefaultBipodComp::applyBodyPose(anim::Skeleton& skeleton)
{
    if (!m_poseActive || !m_poseSystem)
        return;
    if (g_bipodExperimental.pose != 1 || skeleton.m_boneCount <= kFirstUpperBone)
    {
        m_poseSystem->applyOnSkeleton(&skeleton, false);
        return;
    }
    // Hips and legs only: settle the soldier's own animations, remember the upper body, put the
    // gun animation on, then give the upper body back. The weapon hangs on the right arm.
    skeleton.executeAnimations();
    std::vector<Mat4> upper;
    upper.reserve(skeleton.m_boneCount - kFirstUpperBone);
    for (int i = kFirstUpperBone; i < skeleton.m_boneCount; ++i)
        upper.push_back(skeleton.m_bones[i].m_transform);
    m_poseSystem->applyOnSkeleton(&skeleton, false);
    skeleton.executeAnimations();
    for (int i = kFirstUpperBone; i < skeleton.m_boneCount; ++i)
        skeleton.m_bones[i].m_transform = upper[i - kFirstUpperBone];
}

namespace {

// Third-person arm reach (two-bone IK) in the skeleton's model space. A bone matrix keeps its axes
// in rows 0..2 and its position in row 3, so a rotation about a point turns all four.
Vec3 positionOf(const Mat4& m) { return makeVec(m.m[12], m.m[13], m.m[14]); }
Vec3 difference(const Vec3& a, const Vec3& b) { return makeVec(a.x - b.x, a.y - b.y, a.z - b.z); }
float dotOf(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 crossOf(const Vec3& a, const Vec3& b)
{
    return makeVec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}

Vec3 rotatedAbout(const Vec3& v, const Vec3& axis, float cosine, float sine)
{
    const Vec3 c = crossOf(axis, v);
    const float k = dotOf(axis, v) * (1.0f - cosine);
    return makeVec(v.x * cosine + c.x * sine + axis.x * k, v.y * cosine + c.y * sine + axis.y * k,
                   v.z * cosine + c.z * sine + axis.z * k);
}

bool isBelow(const anim::Skeleton& skeleton, int bone, int root)
{
    for (int i = bone, steps = 0; i >= 0 && steps < skeleton.m_boneCount; ++steps)
    {
        if (i == root)
            return true;
        i = skeleton.m_boneTemplates[i].m_parentIndex;
    }
    return false;
}

// Turns `root` and every bone under it about `pivot`; the gun's bones stay.
void turnSubtree(anim::Skeleton& skeleton, int root, const Vec3& pivot, const Vec3& axis,
                 float angle, int gunBone, int gunParts)
{
    const float cosine = std::cos(angle);
    const float sine = std::sin(angle);
    for (int i = 0; i < skeleton.m_boneCount; ++i)
    {
        if ((i >= gunBone && i < gunBone + gunParts) || !isBelow(skeleton, i, root))
            continue;
        Mat4& m = skeleton.m_transforms[i];
        for (int row = 0; row < 3; ++row)
        {
            const Vec3 turned = rotatedAbout(
                makeVec(m.m[row * 4], m.m[row * 4 + 1], m.m[row * 4 + 2]), axis, cosine, sine);
            m.m[row * 4] = turned.x;
            m.m[row * 4 + 1] = turned.y;
            m.m[row * 4 + 2] = turned.z;
        }
        const Vec3 at = rotatedAbout(difference(positionOf(m), pivot), axis, cosine, sine);
        m.m[12] = pivot.x + at.x;
        m.m[13] = pivot.y + at.y;
        m.m[14] = pivot.z + at.z;
    }
}

int namedBone(const anim::Skeleton& skeleton, const char* name)
{
    const int id = anim::BoneManager::getInstance().getBoneNameIndex(name);
    return id < 0 ? -1 : skeleton.getBoneIndex(static_cast<short>(id));
}

// One arm reaches so that its wrist comes to where the animation had it on the gun. `animated` is
// the skeleton before the fit, `weapon` the fit of the gun's bones.
void reachForGun(anim::Skeleton& skeleton, const std::vector<Mat4>& animated, const Mat4& weapon,
                 const char* shoulderName, const char* elbowName, const char* wristName,
                 int gunBone, int gunParts)
{
    const int shoulder = namedBone(skeleton, shoulderName);
    const int elbow = namedBone(skeleton, elbowName);
    const int wrist = namedBone(skeleton, wristName);
    if (shoulder < 0 || elbow < 0 || wrist < 0 || !isBelow(skeleton, wrist, elbow)
        || !isBelow(skeleton, elbow, shoulder))
        return;
    Mat4 held = Mat4::getIdentity();
    held.mult(animated[wrist], weapon);
    const Vec3 target = positionOf(held);
    const Vec3 a = positionOf(skeleton.m_transforms[shoulder]);
    const Vec3 b = positionOf(skeleton.m_transforms[elbow]);
    const Vec3 c = positionOf(skeleton.m_transforms[wrist]);
    const Vec3 ba = difference(a, b);
    const Vec3 bc = difference(c, b);
    const float upper = std::sqrt(dotOf(ba, ba));
    const float lower = std::sqrt(dotOf(bc, bc));
    const Vec3 toTarget = difference(target, a);
    float reach = std::sqrt(dotOf(toTarget, toTarget));
    if (!(upper > 0.01f) || !(lower > 0.01f) || !(reach > 0.01f))
        return;
    reach = clampTo(reach, std::fabs(upper - lower) + 0.01f, (upper + lower) * 0.999f);

    // The elbow first: its angle gives the distance from the shoulder to the wrist.
    Vec3 axis = crossOf(ba, bc);
    float length = std::sqrt(dotOf(axis, axis));
    if (length > 0.00001f)
    {
        axis = makeVec(axis.x / length, axis.y / length, axis.z / length);
        const float now = std::acos(clampTo(dotOf(ba, bc) / (upper * lower), -1.0f, 1.0f));
        const float want = std::acos(clampTo(
            (upper * upper + lower * lower - reach * reach) / (2.0f * upper * lower),
            -1.0f, 1.0f));
        turnSubtree(skeleton, elbow, b, axis, want - now, gunBone, gunParts);
    }
    // Then the whole arm swings about the shoulder onto the target.
    const Vec3 from = difference(positionOf(skeleton.m_transforms[wrist]), a);
    axis = crossOf(from, toTarget);
    length = std::sqrt(dotOf(axis, axis));
    if (length > 0.00001f)
    {
        axis = makeVec(axis.x / length, axis.y / length, axis.z / length);
        turnSubtree(skeleton, shoulder, a, axis, std::atan2(length, dotOf(from, toTarget)),
                    gunBone, gunParts);
    }
    // The hand takes the grip it had on the gun, at the place the arm reaches.
    const Vec3 reached = positionOf(skeleton.m_transforms[wrist]);
    const Vec3 left = difference(reached, target);
    for (int i = 0; i < skeleton.m_boneCount; ++i)
    {
        if ((i >= gunBone && i < gunBone + gunParts) || !isBelow(skeleton, i, wrist))
            continue;
        Mat4 grip = Mat4::getIdentity();
        grip.mult(animated[i], weapon);
        grip.m[12] += left.x;
        grip.m[13] += left.y;
        grip.m[14] += left.z;
        skeleton.m_transforms[i] = grip;
    }
}

} // anonymous namespace

void DefaultBipodComp::applyFirstPerson(anim::Skeleton& skeleton, int gunBone, const Mat4& camera, float dt)
{
    m_lockSeen = false;
    if (gunBone < 0 || skeleton.m_boneCount <= gunBone)
        return;
    // Open legs: a leg part is a rigid part of the gun in its rest pose when it is open, so it takes
    // the gun bone's transform. Eased with the deploy time so the legs do not jump.
    const float time = clampTo(isDeployed() ? m_bipodTemplate->deployTime : m_bipodTemplate->undeployTime,
                               0.1f, 5.0f);
    const float target = isDeployed() && (g_bipodExperimental.openLegs1p || lockOn()) ? 1.0f : 0.0f;
    const float step = dt / time;
    m_legWeight = m_legWeight < target ? std::min(target, m_legWeight + step)
                                       : std::max(target, m_legWeight - step);
    if (m_legWeight > 0.001f)
    {
    const float parts[2] = { m_bipodTemplate->legPart, m_bipodTemplate->legPart2 };
    for (int i = 0; i < 2; ++i)
    {
        const int leg = parts[i] >= 0.0f ? static_cast<int>(parts[i] + 0.5f) : -1;
        if (leg <= 0 || gunBone + leg >= skeleton.m_boneCount)
            continue;
        Mat4& bone = skeleton.m_transforms[gunBone + leg];
        const Mat4& gun = skeleton.m_transforms[gunBone];
        // lockModel: the leg stands on the foot in the deploy heading, not with the gun.
        const Mat4 wanted = lockOn() ? plantedLeg(gun) : gun;
        for (int k = 0; k < 16; ++k)
            bone.m[k] += (wanted.m[k] - bone.m[k]) * m_legWeight;
    }
    }

    // Foot lock: the foot of the first person gun (gun space, ahead and down) goes through the gun
    // bone into the soldier frame and is compared with the point the deploy fixed. The remaining
    // error moves every first person bone, so the hands stay on the gun. Zoomed, only the part along
    // the view moves, so the sights stay on the aim line. No aim or bullet reads these bones.
    Vec3 wanted = makeVec(0.0f, 0.0f, 0.0f);
    if (g_bipodExperimental.footLock1p && m_footTargetValid && isDeployed())
    {
        const BipodExperimentalSettings& settings = g_bipodExperimental;
        const float ahead = settings.gunFootForward >= 0.0f ? settings.gunFootForward
                                                           : m_bipodTemplate->gunFootForward;
        float down = settings.gunFootDown >= 0.0f ? settings.gunFootDown
                                                  : m_bipodTemplate->gunFootDown;
        if (lockOn())
            down -= legHeightNow();     // lockModel: the point held is the hinge at the top of the legs
        const Mat4& gun = skeleton.m_transforms[gunBone];
        m_visibleFoot = makeVec(gun.m[12] + gun.m[8] * ahead - gun.m[4] * down,
                                gun.m[13] + gun.m[9] * ahead - gun.m[5] * down,
                                gun.m[14] + gun.m[10] * ahead - gun.m[6] * down);
        wanted = makeVec(m_footTarget.x - m_visibleFoot.x, m_footTarget.y - m_visibleFoot.y,
                         m_footTarget.z - m_visibleFoot.z);
        if (isZoomedNow())
        {
            const float along = wanted.x * camera.m[8] + wanted.y * camera.m[9] + wanted.z * camera.m[10];
            wanted = makeVec(camera.m[8] * along, camera.m[9] * along, camera.m[10] * along);
        }
        const float length = std::sqrt(wanted.x * wanted.x + wanted.y * wanted.y + wanted.z * wanted.z);
        const float limit = 0.35f;
        if (length > limit)
            wanted = makeVec(wanted.x * limit / length, wanted.y * limit / length,
                             wanted.z * limit / length);
        m_lockWanted = wanted;
        m_lockSeen = true;
    }
    const float ease = clampTo(dt * 12.0f, 0.0f, 1.0f);
    m_lockApplied = makeVec(m_lockApplied.x + (wanted.x - m_lockApplied.x) * ease,
                            m_lockApplied.y + (wanted.y - m_lockApplied.y) * ease,
                            m_lockApplied.z + (wanted.z - m_lockApplied.z) * ease);
    if (m_footTargetValid)
    {
        // [TEMP] bipod anchor log: once per second, distance foot to anchor in cm. 3P = what the eye
        // shift leaves; 1P = what the lock wants (visible first person foot to anchor); applied =
        // the eased move.
        const int tick = WorldPref::getTickCount();
        if (tick - m_tempAnchorTick >= 120 || tick < m_tempAnchorTick)
        {
            m_tempAnchorTick = tick;
            const Vec3 e3 = m_footError;
            const Vec3 w = m_lockWanted;
            const Vec3 a = m_lockApplied;
            tempbipod::anchor(tick, 100.0f * std::sqrt(e3.x * e3.x + e3.y * e3.y + e3.z * e3.z),
                              m_lockSeen ? 100.0f * std::sqrt(w.x * w.x + w.y * w.y + w.z * w.z) : -1.0f,
                              100.0f * std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z),
                              isZoomedNow(), m_deployPose, "bipod");
            // [TEMP] lockModel: the hinge error in 3P (eye shift) and 1P (after the lock), cm.
            const Vec3 r = makeVec(m_footTarget.x - m_visibleFoot.x - m_lockApplied.x,
                                   m_footTarget.y - m_visibleFoot.y - m_lockApplied.y,
                                   m_footTarget.z - m_visibleFoot.z - m_lockApplied.z);
            tempbipod::lockModel(tick, g_bipodExperimental.lockModel,
                                 100.0f * std::sqrt(e3.x * e3.x + e3.y * e3.y + e3.z * e3.z),
                                 m_lockSeen ? 100.0f * std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z) : -1.0f,
                                 isZoomedNow(), m_blockHit);
        }
    }
    if (std::fabs(m_lockApplied.x) + std::fabs(m_lockApplied.y) + std::fabs(m_lockApplied.z) > 0.0005f)
    {
        for (int i = 0; i < skeleton.m_boneCount; ++i)
        {
            skeleton.m_transforms[i].m[12] += m_lockApplied.x;
            skeleton.m_transforms[i].m[13] += m_lockApplied.y;
            skeleton.m_transforms[i].m[14] += m_lockApplied.z;
        }
    }
}

bool DefaultBipodComp::steadyFirstPerson() const
{
    return g_bipodExperimental.springHold && isDeployed() && !m_ducked;
}

bool DefaultBipodComp::applyGunFit(anim::Skeleton& skeleton, int gunBone)
{
    if (gunBone < 0 || skeleton.m_boneCount <= gunBone)
        return false;
    const int easeTicks = g_bipodExperimental.fitEase;
    if (!m_fitActive)
    {
        // The fit went away (bipod lifted, left): the body eases back instead of snapping.
        const int since = WorldPref::getTickCount() - m_fitLastApplyTick;
        if (easeTicks <= 0 || since < 0 || since >= easeTicks)
            return false;
        const float keep = 1.0f - static_cast<float>(since) / static_cast<float>(easeTicks);
        for (int i = 0; i < skeleton.m_boneCount; ++i)
        {
            skeleton.m_transforms[i].m[12] += m_fadeShift.x * keep;
            skeleton.m_transforms[i].m[13] += m_fadeShift.y * keep;
            skeleton.m_transforms[i].m[14] += m_fadeShift.z * keep;
        }
        return true;
    }
    const Mat4 gun = skeleton.m_transforms[gunBone];
    Mat4 fit = m_fitGun;
    // Lying down the body never goes below where its own animation puts it: the gun stays on the
    // body's side of the aim line rather than the body sinking into the ground.
    if (m_fitProne && !g_bipodExperimental.proneDrop && fit.m[13] < gun.m[13])
        fit.m[13] = gun.m[13];
    Vec3 moved = makeVec(fit.m[12] - gun.m[12], fit.m[13] - gun.m[13],
                         fit.m[14] - gun.m[14]);
    const float length = std::sqrt(moved.x * moved.x + moved.y * moved.y + moved.z * moved.z);
    // Ease in: a new fit (the bipod just went down, or came back) starts at nothing.
    const int nowTick = WorldPref::getTickCount();
    if (nowTick - m_fitLastApplyTick > 2 || nowTick < m_fitLastApplyTick)
        m_fitStartTick = nowTick;
    m_fitLastApplyTick = nowTick;
    float weight = 1.0f;
    if (easeTicks > 0)
        weight = clampTo(static_cast<float>(nowTick - m_fitStartTick) / static_cast<float>(easeTicks),
                         0.0f, 1.0f);

    // The body turns with the gun's heading, about the gun; only the gun takes its pitch.
    float turn = 0.0f;
    if (gun.m[8] * gun.m[8] + gun.m[10] * gun.m[10] > 0.04f)
    {
        const float degrees = 57.2957795f;
        turn = wrapDegrees((std::atan2(fit.m[8], fit.m[10])
                            - std::atan2(gun.m[8], gun.m[10])) * degrees);
    }
    const int tick = WorldPref::getTickCount();
    if (tick - m_tempFitTick >= 60 || tick < m_tempFitTick)    // [TEMP] bipod fit log
    {
        m_tempFitTick = tick;
        tempbipod::fit(tick, length <= kMaxGunMove, moved.x, moved.y, moved.z, turn, gun,
                       fit);
    }
    if (!(length <= kMaxGunMove))
        return false;

    // The gun parts go the whole way; the body's own level move is cut for a lying soldier (it
    // slid the whole body back along the ground and the legs into it), and everything is eased.
    float bodyX = fit.m[12];
    float bodyZ = fit.m[14];
    if (m_fitProne && g_bipodExperimental.proneMoveMax >= 0.0f)
    {
        const float level = std::sqrt(moved.x * moved.x + moved.z * moved.z);
        if (level > g_bipodExperimental.proneMoveMax && level > 0.0001f)
        {
            const float scale = g_bipodExperimental.proneMoveMax / level;
            bodyX = gun.m[12] + moved.x * scale;
            bodyZ = gun.m[14] + moved.z * scale;
            turn *= scale;
        }
    }
    // clipGuard, lying: the body's level move stops short of a wall (probe from the soldier's
    // origin, a little above the ground, along the move).
    m_bodyBlocked = false;
    if (m_fitProne && g_bipodExperimental.clipGuard && m_lastState.soldier)
    {
        const float dx = bodyX - gun.m[12];
        const float dz = bodyZ - gun.m[14];
        const float travel = std::sqrt(dx * dx + dz * dz);
        if (travel > 0.0001f)
        {
            const Mat4& frame = m_lastState.soldier->getAbsoluteTransformation();
            const Vec3 from = toWorld(frame, makeVec(0.0f, kBodyRayHeight, 0.0f));
            const Vec3 to = toWorld(frame, makeVec(dx, kBodyRayHeight, dz));
            const float clearance = clipClearance();
            const float reach = (travel + clearance) / travel;
            const Vec3 direction = makeVec((to.x - from.x) * reach, (to.y - from.y) * reach,
                                           (to.z - from.z) * reach);
            Vec3 point;
            Vec3 normal;
            if (castRay(m_lastState.soldier, from, direction, point, normal))
            {
                const float hx = point.x - from.x;
                const float hy = point.y - from.y;
                const float hz = point.z - from.z;
                const float scale = clampTo(
                    (std::sqrt(hx * hx + hy * hy + hz * hz) - clearance) / travel, 0.0f, 1.0f);
                bodyX = gun.m[12] + dx * scale;
                bodyZ = gun.m[14] + dz * scale;
                turn *= scale;
                m_bodyBlocked = lockOn() && scale < 0.999f;   // lockModel: limitLook stops the look
            }
        }
    }
    bodyX = gun.m[12] + (bodyX - gun.m[12]) * weight;
    bodyZ = gun.m[14] + (bodyZ - gun.m[14]) * weight;
    turn *= weight;
    fit.m[12] = gun.m[12] + (fit.m[12] - gun.m[12]) * weight;
    fit.m[13] = gun.m[13] + (fit.m[13] - gun.m[13]) * weight;
    fit.m[14] = gun.m[14] + (fit.m[14] - gun.m[14]) * weight;

    // Lying, the gun stays with the body: the arms cannot reach a gun half a metre away.
    if (m_fitProne && g_bipodExperimental.proneMoveMax >= 0.0f && g_bipodExperimental.armIk)
    {
        fit.m[12] = bodyX;
        fit.m[14] = bodyZ;
    }

    Mat4 body = Mat4::getIdentity();
    setRotateYDeg(body, turn);
    body.m[12] = bodyX
        - (gun.m[12] * body.m[0] + gun.m[13] * body.m[4] + gun.m[14] * body.m[8]);
    // Standing and crouched: the body moves only a little in height, so the feet stay on the
    // ground when the aim goes beyond the animation's range. The gun parts still go to the aim
    // line in full (`weapon` below). Lying keeps its own rule above.
    float bodyY = fit.m[13];
    float clampedBy = 0.0f;
    if (!m_fitProne && g_bipodExperimental.fitLimit >= 1)
    {
        const float rise = clampTo(fit.m[13] - gun.m[13], -g_bipodExperimental.fitDropMax,
                                   g_bipodExperimental.fitLiftMax);
        clampedBy = (fit.m[13] - gun.m[13]) - rise;
        bodyY = gun.m[13] + rise;
    }
    if (clampedBy != 0.0f && (tick - m_tempLimitTick >= 60 || tick < m_tempLimitTick))
    {
        m_tempLimitTick = tick;                                 // [TEMP] bipod limit log
        tempbipodlimit::bodyClamp(tick, fit.m[13] - gun.m[13], clampedBy);
    }
    body.m[13] = bodyY
        - (gun.m[12] * body.m[1] + gun.m[13] * body.m[5] + gun.m[14] * body.m[9]);
    body.m[14] = bodyZ
        - (gun.m[12] * body.m[2] + gun.m[13] * body.m[6] + gun.m[14] * body.m[10]);
    // What the fade out needs: the body's move at this point.
    m_fadeShift = makeVec(bodyX - gun.m[12], bodyY - gun.m[13], bodyZ - gun.m[14]);
    Mat4 inverse = Mat4::getIdentity();
    inverse.setInverse(gun);
    Mat4 weapon = Mat4::getIdentity();
    weapon.mult(inverse, fit);
    const std::vector<Mat4> animated(skeleton.m_transforms,
                                     skeleton.m_transforms + skeleton.m_boneCount);
    for (int i = 0; i < skeleton.m_boneCount; ++i)
    {
        const bool part = i >= gunBone && i < gunBone + kGunParts;
        skeleton.m_transforms[i].mult(animated[i], part ? weapon : body);
    }
    if (lockOn())
        plantLegs(skeleton, gunBone, weight);
    if (g_bipodExperimental.armIk)
    {
        reachForGun(skeleton, animated, weapon, "right_shoulder", "right_elbow", "R_wrist",
                    gunBone, kGunParts);
        reachForGun(skeleton, animated, weapon, "left_shoulder", "left_elbow", "L_wrist",
                    gunBone, kGunParts);
    }
    return true;
}

// The same placement as updateBodyPose makes, for the height only: with the yaw about the vertical
// axis the up and forward axes' heights depend on the pitch alone.
// lockModel: one truth for the foot and the hinge, from the weapon's own data. The foot in gun space
// (gunFootForward ahead, gunFootDown down), the gun in the camera in the zoom pose (gunCamForward,
// gunCamUp; derived from pivotDistance/pivotHeight when the weapon has none) and the leg height.
bool DefaultBipodComp::lockOn() const
{
    return m_lockActive && !m_sillRest && m_bipodTemplate->pivotDistance > 0.0f;
}

float DefaultBipodComp::legHeightNow() const
{
    return m_bipodTemplate->legHeight >= 0.0f ? m_bipodTemplate->legHeight : kLegHeight;
}

void DefaultBipodComp::footData(float& ahead, float& down) const
{
    const BipodExperimentalSettings& settings = g_bipodExperimental;
    ahead = settings.gunFootForward >= 0.0f ? settings.gunFootForward
                                            : m_bipodTemplate->gunFootForward;
    down = settings.gunFootDown >= 0.0f ? settings.gunFootDown : m_bipodTemplate->gunFootDown;
}

void DefaultBipodComp::camGunData(float& forward, float& up) const
{
    float ahead = 0.0f;
    float down = 0.0f;
    footData(ahead, down);
    if (m_bipodTemplate->gunCamForward > -50.0f && m_bipodTemplate->gunCamUp > -50.0f)
    {
        forward = m_bipodTemplate->gunCamForward;
        up = m_bipodTemplate->gunCamUp;
        return;
    }
    forward = m_bipodTemplate->pivotDistance - ahead;
    up = m_bipodTemplate->pivotHeight + down;
}

float DefaultBipodComp::pivotDistanceNow() const
{
    if (lockOn())
    {
        float ahead = 0.0f;
        float down = 0.0f;
        float forward = 0.0f;
        float up = 0.0f;
        footData(ahead, down);
        camGunData(forward, up);
        return forward + ahead + g_bipodExperimental.pivotDistanceAdd;
    }
    return m_bipodTemplate->pivotDistance + g_bipodExperimental.pivotDistanceAdd;
}

float DefaultBipodComp::pivotHeightNow() const
{
    if (lockOn())
    {
        float ahead = 0.0f;
        float down = 0.0f;
        float forward = 0.0f;
        float up = 0.0f;
        footData(ahead, down);
        camGunData(forward, up);
        return up - down + g_bipodExperimental.pivotHeightAdd;
    }
    // Without the bipod under it the gun itself is what stands on the support.
    const float height = m_sillRest ? g_bipodExperimental.sillRestHeight
                                    : m_bipodTemplate->pivotHeight;
    return height + g_bipodExperimental.pivotHeightAdd;
}

float DefaultBipodComp::gunHeightAdd(int pose) const
{
    return pose == SoldierPose_Stand ? g_bipodExperimental.gunHeightStand
         : pose == SoldierPose_Crouch ? g_bipodExperimental.gunHeightCrouch : 0.0f;
}

float DefaultBipodComp::fitHeightAt(float eyeY, float referencePitch, float pitchDegrees,
                                    int pose) const
{
    const BipodExperimentalSettings& settings = g_bipodExperimental;
    // The eye follows the foot, which stays on the support: the foot's place is the one the eye
    // and the view at `referencePitch` give. Only the gun's offset from the foot turns with the pitch.
    Mat4 refPitchM = Mat4::getIdentity();
    setRotateXDeg(refPitchM, referencePitch);
    Mat4 yawM = Mat4::getIdentity();
    Mat4 refView = Mat4::getIdentity();
    refView.rotMult(refPitchM, yawM);
    const Vec3 foot = footOffset(
        refView, clampTo(pivotDistanceNow(), 0.0f, kMaxPivot),
        clampTo(pivotHeightNow(), -kMaxHeight, kMaxHeight));
    Mat4 pitchM = Mat4::getIdentity();
    setRotateXDeg(pitchM, pitchDegrees);
    Mat4 view = Mat4::getIdentity();
    view.rotMult(pitchM, yawM);
    const float ahead = settings.gunFootForward >= 0.0f ? settings.gunFootForward
                                                       : m_bipodTemplate->gunFootForward;
    const float down = settings.gunFootDown >= 0.0f ? settings.gunFootDown
                                                    : m_bipodTemplate->gunFootDown;
    const Vec3 back = footOffset(view, -ahead, down);
    return eyeY + foot.y + back.y + gunHeightAdd(pose);
}

const char* DefaultBipodComp::deployWindowRefusal(const BipodSoldierState& state, const Vec3& rest)
{
    const BipodExperimentalSettings& settings = g_bipodExperimental;
    if (settings.deployCheck <= 0 || !m_eyeBaseValid || state.prone
        || !(m_bipodTemplate->pivotDistance > 0.0f))
        return 0;
    // The snap of this deploy moves the eye; the body then has to follow the aim line from there.
    computeSnap(state, rest);
    const float fit = fitHeightAt(m_eyeBaseY + m_snap, state.aimPitch, state.aimPitch, state.pose);
    const float low = sitHeight() - settings.fitSlack - settings.deployMargin;
    const float high = standHeight() + settings.fitSlack;
    const char* verdict = 0;
    if (fit < low)
        verdict = "support too high for pose";
    else if (fit > high && settings.deployCheck >= 2)
        verdict = "support too low for pose";
    tempbipodlimit::deployCheck(state.tick, state.pose, state.aimPitch, m_snap, fit, low, high,
                                verdict ? verdict : "ok");     // [TEMP] bipod limit log
    return verdict;
}

float DefaultBipodComp::snapTime() const
{
    if (lockOn())
        return clampTo(g_bipodExperimental.lockSnapTime, 0.0f, 2.0f);
    const float all = g_bipodExperimental.snapTime;
    return clampTo(all >= 0.0f ? all : m_bipodTemplate->snapTime, 0.0f, 2.0f);
}

void DefaultBipodComp::publishSettings(int tick, IPlayer& player)
{
    std::vector<float> now;
    packSettings(now);
    if (now == m_sentSettings && tick - m_settingsTick < kSettingsResend
        && tick >= m_settingsTick)
        return;
    m_sentSettings = now;
    m_settingsTick = tick;
    for (int i = 0; i < kSettingCount; ++i)
    {
        game->sendGameEventIfPlaying(
            static_cast<unsigned int>(player.getId()),
            new PlayerTearGassedEvent(player.getId(), kBipodSetting + static_cast<float>(i),
                                      now[i], 0.0f));
    }
}

bool DefaultBipodComp::getBodyOffset(Vec3& offset) const
{
    offset = m_bodyOffset;
    return offset.x != 0.0f || offset.y != 0.0f || offset.z != 0.0f;
}

void DefaultBipodComp::publishBodyPose(int tick, IPlayer& player)
{
    const bool posed = m_deployed && !m_ducked;
    const Vec3 shift = posed ? m_eyeShift : makeVec(0.0f, 0.0f, 0.0f);
    if (posed)
    {
        const float dx = shift.x - m_sentShift.x;
        const float dy = shift.y - m_sentShift.y;
        const float dz = shift.z - m_sentShift.z;
        const bool moved = dx * dx + dy * dy + dz * dz > kPoseShiftStep * kPoseShiftStep;
        if (m_sentPosed && tick - m_sentTick < (moved ? kPoseSendGap : kPoseResend))
            return;
    }
    else if (!m_sentPosed)
        return;
    m_sentPosed = posed;
    m_sentTick = tick;
    m_sentShift = shift;
    game->sendGameEventToAllPlaying(new PlayerTearGassedEvent(
        player.getId(), posed ? shift.x : kBipodNotPosed, shift.y, shift.z));
}

// What the eye shift does not carry: the prone leg crawl and the rest without bipod.
void DefaultBipodComp::publishNetState(int tick, IPlayer& player)
{
    const bool turning = g_bipodExperimental.netTurn && m_deployed
        && m_deployPose == SoldierPose_Prone && tick - m_pushLastTick <= kTurnGapTicks;
    const int turn = turning ? (m_pushSign > 0.0f ? 1 : -1) : 0;
    const bool sill = m_deployed && m_sillRest;
    const bool same = turn == m_sentTurn && sill == m_sentSillRest;
    if (same && ((turn == 0 && !sill)
                 || (tick - m_sentStateTick < kStateResend && tick >= m_sentStateTick)))
        return;
    m_sentTurn = turn;
    m_sentSillRest = sill;
    m_sentStateTick = tick;
    game->sendGameEventToAllPlaying(new PlayerTearGassedEvent(
        player.getId(), kBipodState, static_cast<float>(turn), sill ? 1.0f : 0.0f));
}

BipodExperimentalSettings& bipodExperimental()
{
    return g_bipodExperimental;
}

// Live sideways redeploy per stance: pushing the view past the arc lifts the bipod and it goes
// down again where the view stops. Prone is `turnRedeploy`, the others have their own switch;
// all of them sit under the `experimental` master.
bool turnRedeployAllowed(int pose)
{
    if (!g_bipodExperimental.enabled)
        return false;
    if (pose == SoldierPose_Prone)
        return g_bipodExperimental.turnRedeploy;
    return pose == SoldierPose_Crouch ? g_bipodExperimental.turnRedeployCrouch
         : pose == SoldierPose_Stand ? g_bipodExperimental.turnRedeployStand : false;
}

// Clearance of the shifted eye and of the lying body from walls: clipGuard widens it.
float clipClearance()
{
    return g_bipodExperimental.clipGuard
        ? clampTo(g_bipodExperimental.clipGuardRadius, kEyeClearance, 0.6f) : kEyeClearance;
}

bool bipodExperimentOn(bool BipodExperimentalSettings::*flag)
{
    return g_bipodExperimental.enabled && g_bipodExperimental.*flag;
}

void DefaultBipodComp::addRef() { WeaponComp::addRef(); }
int DefaultBipodComp::getRef() { return WeaponComp::getRef(); }
int DefaultBipodComp::release() { return WeaponComp::release(); }

// The component does not answer IID_IWeaponComp: GenericFireArm drives no part of it.
void* DefaultBipodComp::queryInterface(unsigned int iid) const
{
    DefaultBipodComp* const self = const_cast<DefaultBipodComp*>(this);
    if (iid == IID_IBase || iid == IID_IObjectComponent)
        return static_cast<IObjectComponent*>(self);
    if (iid == IID_IWeaponBipodComp)
        return static_cast<IWeaponBipodComp*>(self);
    return 0;
}

unsigned int DefaultBipodComp::getInterfaceID() const
{
    return IID_IWeaponBipodComp;
}

bool DefaultBipodComp::isFresh(int tick) const
{
    // A replayed tick lies before m_lastTick and counts as fresh.
    return m_seen && tick - m_lastTick <= kStaleTicks;
}

bool DefaultBipodComp::isDeployed() const
{
    // Ducked behind the support the weapon is not resting on it.
    return m_deployed && !m_ducked && isFresh(WorldPref::getTickCount());
}

bool DefaultBipodComp::blocksFire() const
{
    const int now = WorldPref::getTickCount();
    return (m_deploying || m_undeployLeft > 0.0f || (m_deployed && m_ducked)) && isFresh(now);
}

bool DefaultBipodComp::deployedAt(int tick) const
{
    if (!m_everDeployed || tick < m_deployTick)
        return false;
    return m_deployed ? isFresh(tick) : tick < m_leaveTick;
}

bool DefaultBipodComp::holdsJump(int tick) const
{
    return !g_bipodExperimental.jumpSprintLifts && deployedAt(tick);
}

bool DefaultBipodComp::locksMovement(int tick) const
{
    return bipodExperimentOn(&BipodExperimentalSettings::lock) && deployedAt(tick);
}

void DefaultBipodComp::startDeploying(int tick, bool noZoom, const char* by)
{
    m_deploying = true;
    m_deployNoZoom = noZoom;
    m_readyTime = 0.0f;
    m_canDeploy = false;
    m_autoRedeploy = false;
    tempbipod::started(getObject(), tick, by);
}

bool DefaultBipodComp::onAimPress(int tick, bool zoomed)
{
    if (!m_seen || !isFresh(tick) || tick <= m_lastPressTick)
        return false;
    m_lastPressTick = tick;
    const bool startAds = m_bipodTemplate->startAds;    // 1: deploy into the sights, 0: no zoom

    if (m_deployed && m_ducked)
        return true;                    // ducked behind the support: no zoom
    if (m_deployed)
    {
        // startAds 1: leaving the sights lifts the bipod (as in RO2), unless
        // stayDeployedAfterAds. startAds 0 or that switch: the press only zooms in and out; moving
        // lifts the bipod.
        if (startAds && !staysDeployedAfterAds(*m_bipodTemplate) && zoomed)
        {
            tempbipod::left("aim press", tick);
            leave(tick, true);
        }
        return false;
    }
    if (m_deploying)
        return !startAds;               // startAds 1: the press zooms out, which cancels the deploy
    if (zoomed || m_undeployLeft > 0.0f || !m_stateValid || tick - m_lastTick > 1)
    {
        if (!zoomed)                                        // [TEMP] bipod press log
            tempbipod::pressIgnored(tick, m_undeployLeft > 0.0f ? "undeploying"
                                          : !m_stateValid ? "state" : "old state",
                                    m_tempBlocked, m_airTime <= 0.0f);
        return false;
    }

    Vec3 rest;
    float distance = 0.0f;
    if (!probeSupport(m_lastState, rest, distance, true))
        return false;                   // nothing to rest on: an ordinary zoom
    startDeploying(tick, !startAds, "press");
    return !startAds;                   // startAds 1: the weapon zooms as usual
}

void DefaultBipodComp::updateAnimationMessage()
{
    unsigned int message = 0;
    if (m_deploying)
        message = kMessageDeploying;
    else if (m_deployed)
        message = m_ducked ? kMessageDucked : kMessageDeployed;
    else if (m_undeployLeft > 0.0f)
        message = kMessageUndeploying;
    if (message == m_animationMessage)
        return;
    IObject* const object = getObject();
    IAnimatedBundle* const animated = object
        ? static_cast<IAnimatedBundle*>(object->queryInterface(IID_IAnimatedBundle))
        : 0;
    if (!animated)
        return;
    if (m_animationMessage)
        animated->clearTriggerMessage(static_cast<int>(m_animationMessage));
    if (message)
        animated->setTriggerMessage(static_cast<int>(message));
    m_animationMessage = message;
}

bool DefaultBipodComp::canDeploy() const
{
    return m_canDeploy && !m_deployed && isFresh(WorldPref::getTickCount());
}

void DefaultBipodComp::getHudIcons(const char*& readyIcon, const char*& deployedIcon, int& x,
                                   int& y) const
{
    readyIcon = m_bipodTemplate->readyIcon.c_str();
    deployedIcon = m_bipodTemplate->deployedIcon.c_str();
    x = m_bipodTemplate->iconPosX;
    y = m_bipodTemplate->iconPosY;
}

// True while the weapon's sights are up (zoom 1 or more). Deployed and not zoomed is the "hip"
// case: the bipod still steadies the weapon, but less than looking through the sights.
bool DefaultBipodComp::isZoomedNow() const
{
    IObject* const object = getObject();
    IWeaponObject* const weapon = object
        ? static_cast<IWeaponObject*>(object->queryInterface(IID_IWeaponObject))
        : 0;
    return weapon && weapon->getZoom() >= 1;
}

// lockModel: would the eye be in a wall or the ground if the view looked here? The eye position is
// built the way applyEyeShift builds it (hinge model, without the small anchor catch-up) and a ray
// runs from the last clear eye position to it, plus the clearance.
// lockModel: the leg part's matrix. The legs keep the deploy's orientation (pitch and yaw of the deploy
// aim; yaw follows the view only beyond kLegFollowFree degrees) and the hinge, which the gun carries,
// stays on the hinge: so the foot, straight below it, stays on its point while the gun turns.
Mat4 DefaultBipodComp::plantedLeg(const Mat4& gun) const
{
    float ahead = 0.0f;
    float down = 0.0f;
    footData(ahead, down);
    const float up = legHeightNow() - down;     // the hinge, up from the gun origin (negative: below)
    const float turned = wrapDegrees(m_lastAimYaw - m_baseYaw);
    const float extra = turned > kLegFollowFree ? turned - kLegFollowFree
        : (turned < -kLegFollowFree ? turned + kLegFollowFree : 0.0f);
    Mat4 pitchM = Mat4::getIdentity();
    setRotateXDeg(pitchM, m_basePitch);
    Mat4 yawM = Mat4::getIdentity();
    setRotateYDeg(yawM, m_baseYaw + extra - m_lockFacing);
    Mat4 leg = Mat4::getIdentity();
    leg.rotMult(pitchM, yawM);
    // The foot: the hinge the gun carries, the leg height down along the deploy's up.
    Mat4 yawBase = Mat4::getIdentity();
    setRotateYDeg(yawBase, m_baseYaw - m_lockFacing);
    Mat4 deploy = Mat4::getIdentity();
    deploy.rotMult(pitchM, yawBase);
    const Vec3 hingeGun = footOffset(gun, ahead, up);
    const float legHeight = legHeightNow();
    const Vec3 foot = makeVec(gun.m[12] + hingeGun.x - deploy.m[4] * legHeight,
                              gun.m[13] + hingeGun.y - deploy.m[5] * legHeight,
                              gun.m[14] + hingeGun.z - deploy.m[6] * legHeight);
    // The leg part's own foot point (ahead, down in its frame) goes on it.
    const Vec3 footLeg = footOffset(leg, ahead, -down);
    leg.m[12] = foot.x - footLeg.x;
    leg.m[13] = foot.y - footLeg.y;
    leg.m[14] = foot.z - footLeg.z;
    return leg;
}

void DefaultBipodComp::plantLegs(anim::Skeleton& skeleton, int gunBone, float weight) const
{
    const float parts[2] = { m_bipodTemplate->legPart, m_bipodTemplate->legPart2 };
    for (int i = 0; i < 2; ++i)
    {
        const int leg = parts[i] >= 0.0f ? static_cast<int>(parts[i] + 0.5f) : -1;
        if (leg <= 0 || gunBone + leg >= skeleton.m_boneCount)
            continue;
        const Mat4 wanted = plantedLeg(skeleton.m_transforms[gunBone]);
        Mat4& bone = skeleton.m_transforms[gunBone + leg];
        for (int k = 0; k < 16; ++k)
            bone.m[k] += (wanted.m[k] - bone.m[k]) * weight;
    }
}

bool DefaultBipodComp::lockLookBlocked(float yaw, float pitch) const
{
    if (!m_lockCamValid || !m_lastState.soldier)
        return false;
    Mat4 look = Mat4::getIdentity();
    Mat4 pitchMat = Mat4::getIdentity();
    setRotateXDeg(pitchMat, pitch);
    Mat4 yawMat = Mat4::getIdentity();
    setRotateYDeg(yawMat, yaw - m_lockFacing);
    look.rotMult(pitchMat, yawMat);
    look.m[12] = m_lockCam.x;
    look.m[13] = m_lockCam.y;
    look.m[14] = m_lockCam.z;
    const Vec3 planSaved = m_footPlan;          // deployedEyeShift leaves its working values behind
    const Vec3 termSaved = m_zoomTerm;
    const Vec3 shift = deployedEyeShift(m_lockFacing, look);
    m_footPlan = planSaved;
    m_zoomTerm = termSaved;
    Mat4 frame = Mat4::getIdentity();
    setRotateYDeg(frame, m_lockFacing);
    frame.m[12] = m_frame.m[12];
    frame.m[13] = m_frame.m[13];
    frame.m[14] = m_frame.m[14];
    const Vec3 eye = toWorld(frame, makeVec(look.m[12] + shift.x, look.m[13] + shift.y,
                                           look.m[14] + shift.z));
    const Vec3 from = m_lockEye;
    const float clearance = clipClearance();
    const Vec3 move = makeVec(eye.x - from.x, eye.y - from.y, eye.z - from.z);
    const float length = std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
    if (length < 0.0005f)
        return false;
    const float reach = (length + clearance) / length;
    return !isRayClear(m_lastState.soldier, from,
                       makeVec(move.x * reach, move.y * reach, move.z * reach));
}

float DefaultBipodComp::getDeviationModifier() const
{
    if (!isDeployed())
        return 1.0f;
    return isZoomedNow() ? m_bipodTemplate->deviationModifier
                         : m_bipodTemplate->deviationModifierHip;
}

float DefaultBipodComp::getRecoilModifier() const
{
    if (!isDeployed())
        return 1.0f;
    return isZoomedNow() ? m_bipodTemplate->recoilModifier
                         : m_bipodTemplate->recoilModifierHip;
}

void DefaultBipodComp::limitLook(int tick, float aimYaw, float aimPitch, float& yawDelta,
                                 float& pitchDelta) const
{
    if (!deployedAt(tick))
        return;
    if (m_deployed && m_ducked)
    {
        const float yawArc = m_yawArc < kDuckYawArc ? m_yawArc : kDuckYawArc;
        limitAxis(wrapDegrees(aimYaw - m_baseYaw), yawArc, yawArc, yawDelta);
        limitAxis(wrapDegrees(aimPitch - m_basePitch), kDuckPitchArc, kDuckPitchArc, pitchDelta);
        return;
    }
    const float yawWanted = yawDelta;
    // lockModel: a look that would put the eye in a wall or the ground is cut, per axis. A look
    // back toward the deploy's aim is always allowed, so the view never gets stuck.
    if (lockOn() && m_deployed && m_lockCamValid && (yawDelta != 0.0f || pitchDelta != 0.0f)
        && (m_bodyBlocked || lockLookBlocked(aimYaw + yawDelta, aimPitch + pitchDelta)))
    {
        const float yawBack = wrapDegrees(aimYaw - m_baseYaw);
        tempbipod::lookStop(tick, yawDelta, pitchDelta);     // [TEMP]
        const float pitchBack = aimPitch - m_basePitch;
        const bool yawHome = (yawBack > 0.0f && yawDelta < 0.0f) || (yawBack < 0.0f && yawDelta > 0.0f);
        const bool pitchHome = (pitchBack > 0.0f && pitchDelta < 0.0f)
            || (pitchBack < 0.0f && pitchDelta > 0.0f);
        if (m_bodyBlocked)
        {
            // Lying with the body against a wall: only a look back toward the deploy aim goes on.
            if (!yawHome)
                yawDelta = 0.0f;
            if (!pitchHome)
                pitchDelta = 0.0f;
        }
        else if (!yawHome && !pitchHome)
        {
            const float tryYaw = yawDelta;
            const float tryPitch = pitchDelta;
            if (tryYaw != 0.0f && !lockLookBlocked(aimYaw + tryYaw, aimPitch))
                pitchDelta = 0.0f;
            else if (tryPitch != 0.0f && !lockLookBlocked(aimYaw, aimPitch + tryPitch))
                yawDelta = 0.0f;
            else
            {
                yawDelta = 0.0f;
                pitchDelta = 0.0f;
            }
        }
        else
        {
            if (!yawHome)
                yawDelta = 0.0f;
            if (!pitchHome)
                pitchDelta = 0.0f;
        }
    }
    limitAxis(wrapDegrees(aimYaw - m_baseYaw), m_yawArc, m_yawArc, yawDelta);
    // Positive pitch is down.
    limitAxis(wrapDegrees(aimPitch - m_basePitch), m_pitchUp, m_pitchArc, pitchDelta);

    // fitLimit 2, standing and crouched: a look that would take the gun out of the height window
    // is cut, so the soldier is never asked to stretch or sink further than the body limit
    // allows. A look back toward the window is always allowed.
    if (m_deployed && g_bipodExperimental.fitLimit >= 2 && m_eyeBaseValid
        && m_deployPose != SoldierPose_Prone && pitchDelta != 0.0f
        && m_bipodTemplate->pivotDistance > 0.0f)
    {
        const float eyeY = m_eyeBaseY + m_eyeShift.y;
        const float fitNow = fitHeightAt(eyeY, aimPitch, aimPitch, m_deployPose);
        const float fitNew = fitHeightAt(eyeY, aimPitch, aimPitch + pitchDelta, m_deployPose);
        const float low = sitHeight() - g_bipodExperimental.fitSlack;
        const float high = standHeight() + g_bipodExperimental.fitSlack;
        if ((fitNew > high && fitNew > fitNow) || (fitNew < low && fitNew < fitNow))
        {
            static int lastLogTick = 0;                                 // [TEMP] bipod limit log
            if (tick - lastLogTick >= 30 || tick < lastLogTick)
            {
                lastLogTick = tick;
                tempbipodlimit::window(tick, aimPitch, pitchDelta, fitNow, fitNew, low, high);
            }
            pitchDelta = 0.0f;
        }
    }

    // Experimental turn: remember the ticks the view pushes past the yaw arc.
    if (m_deployed && yawWanted != 0.0f && yawDelta != yawWanted)
    {
        if (tick - m_pushLastTick > kTurnGapTicks)
            m_pushFirstTick = tick;
        m_pushLastTick = tick;
        m_pushSign = yawWanted > 0.0f ? 1.0f : -1.0f;
    }
}

// Prone, pushing the view past the yaw arc: the soldier's own prone turn animation (mode 1: a
// turn value for its TurnTrigger, the strafe left and right of 3p_proneStrafe*.baf) or a trigger
// message a modder's MessageTrigger reacts to (mode 2).
bool DefaultBipodComp::getProneTurn(IPlayer* player, float& look, unsigned int& message) const
{
    look = 0.0f;
    message = 0;
    const BipodExperimentalSettings& settings = g_bipodExperimental;
    if (settings.proneTurnAnim <= 0)
        return false;
    float sign = 0.0f;
    const int now = WorldPref::getTickCount();
    if (m_deployed && m_deployPose == SoldierPose_Prone && isFresh(now))
    {
        if (now - m_pushLastTick <= kTurnGapTicks)
            sign = m_pushSign;
    }
#if !DEDICATED
    else if (!m_deployed && player && player != playerManager->getLocalHumanPlayer())
    {
        const std::map<int, RemoteState>::const_iterator it = remoteStates().find(player->getId());
        if (it != remoteStates().end() && now - it->second.tick >= 0
            && now - it->second.tick <= kStateExpire)
            sign = static_cast<float>(it->second.turn);
    }
#endif
    if (sign == 0.0f)
        return false;
    const float direction = settings.proneTurnAnimFlip ? -sign : sign;
    if (settings.proneTurnAnim == 1)
        look = direction * settings.proneTurnAnimSpeed;
    else
        message = direction > 0.0f ? kMessageProneTurnRight : kMessageProneTurnLeft;
    return true;
}

void DefaultBipodComp::removeEyeShift(Vec3& cameraPosition) const
{
    // m_eyeShift is what applyEyeShift last put into the camera, zero when nothing.
    if (m_ducked || !isFresh(WorldPref::getTickCount()))
        return;
    cameraPosition.x -= m_eyeShift.x;
    cameraPosition.y -= m_eyeShift.y;
    cameraPosition.z -= m_eyeShift.z;
}

// The pivot is the bipod foot as aimed at the deploy moment, so deploying does not move the view.
// From there the eye keeps its place relative to the foot as the view turns.
void DefaultBipodComp::applyEyeShift(float facingDegrees, IObject* soldier, Mat4& camera)
{
    m_eyeShift = makeVec(0.0f, 0.0f, 0.0f);
    m_footTargetValid = false;
    // The soldier node's own yaw is of the tick before when this runs (the look turns m_facingDegrees,
    // then the camera is built, and only later the node is rotated), so the frame is built from the
    // facing that the camera uses. Position only comes from the node.
    m_frame = Mat4::getIdentity();
    if (soldier && !g_bipodExperimental.lockModel && !g_bipodExperimental.anchorFoot)
    {
        m_frame = soldier->getAbsoluteTransformation();     // anchorFoot 0 and lockModel 0: as before
    }
    else
    {
        setRotateYDeg(m_frame, facingDegrees);
        if (soldier)
        {
            const Mat4& node = soldier->getAbsoluteTransformation();
            m_frame.m[12] = node.m[12];
            m_frame.m[13] = node.m[13];
            m_frame.m[14] = node.m[14];
        }
    }
    m_lockCam = makeVec(camera.m[12], camera.m[13], camera.m[14]);
    m_lockFacing = facingDegrees;
    m_lockCamValid = true;
    m_blockHit = false;
    Vec3 footBase = makeVec(camera.m[12], camera.m[13], camera.m[14]);
    bool planned = false;
    if (isDeployed() && m_bipodTemplate->pivotDistance > 0.0f)
    {
        // lockModel: the sights blend (about 0.15 s at 60 fps) so zoom in and out never jumps.
        const float zoomWanted = isZoomedNow() ? 1.0f : 0.0f;
        m_zoomBlend += (zoomWanted - m_zoomBlend) * 0.15f;
        m_eyeShift = deployedEyeShift(facingDegrees, camera);
        planned = true;
        // The foot stays on the point the deploy fixed: the eased pose camera (crouch, stand,
        // follow) and the turning body must not carry it along. The eye position of the first
        // deployed frame is the anchor; it turns with the body so it stays on its world point.
        if (g_bipodExperimental.anchorFoot)
        {
            const Vec3 here = makeVec(camera.m[12], camera.m[13], camera.m[14]);
            if (!m_anchorSet)
            {
                m_anchorEye = here;
                if (soldier)
                    m_anchorWorld = toWorld(m_frame, here);
                m_anchorSet = true;
                footBase = here;
            }
            else
            {
                // The anchor is a world point: the soldier turning or stepping does not move it.
                const Vec3 held = soldier ? toLocal(m_frame, m_anchorWorld)
                                          : m_anchorEye;
                footBase = held;
                const float limit = kSillUp + 0.05f;       // a stand/crouch camera ease is 0.3 m
                m_eyeShift = makeVec(
                    m_eyeShift.x + clampTo(held.x - here.x, -limit, limit),
                    m_eyeShift.y + clampTo(held.y - here.y, -limit, limit),
                    m_eyeShift.z + clampTo(held.z - here.z, -limit, limit));
            }
        }
    }
    else if (!m_deployed && m_releaseLeft > 0.0f && isFresh(WorldPref::getTickCount()))
    {
        // Lifted: ease the last shift out over the same time as the snap eases in.
        const float part = clampTo(m_releaseLeft / m_releaseTime, 0.0f, 1.0f);
        m_eyeShift = makeVec(m_releaseShift.x * part, m_releaseShift.y * part,
                             m_releaseShift.z * part);
    }
    else
        return;
    keepEyeClear(soldier, camera);
    if (planned)
    {
        // The foot the deploy fixed, and how far the clamps, the clear-eye limit and the easing
        // leave the foot the eye shift gives from it. The first-person foot lock takes that up.
        const float hingeUp = lockOn() ? legHeightNow() * m_snapBlend : 0.0f;
        const Vec3 to = footOffset(camera, clampTo(pivotDistanceNow(), 0.0f, kMaxPivot),
                                   clampTo(pivotHeightNow(), -kMaxHeight, kMaxHeight) + hingeUp);
        Mat4 baseLook = Mat4::getIdentity();
        {
            Mat4 p = Mat4::getIdentity();
            setRotateXDeg(p, m_basePitch);
            Mat4 y = Mat4::getIdentity();
            setRotateYDeg(y, m_baseYaw - facingDegrees);
            baseLook.rotMult(p, y);
        }
        // lockModel: the point held is the hinge, which stays above the planned foot along the
        // deploy's up; the foot itself is where the legs stand.
        m_footTarget = makeVec(footBase.x + m_footPlan.x + baseLook.m[4] * hingeUp,
                               footBase.y + m_footPlan.y + baseLook.m[5] * hingeUp,
                               footBase.z + m_footPlan.z + baseLook.m[6] * hingeUp);
        m_footError = makeVec(m_footTarget.x - (camera.m[12] + m_eyeShift.x + to.x),
                              m_footTarget.y - (camera.m[13] + m_eyeShift.y + to.y),
                              m_footTarget.z - (camera.m[14] + m_eyeShift.z + to.z));
        m_footTargetValid = true;
    }
    camera.m[12] += m_eyeShift.x;
    camera.m[13] += m_eyeShift.y;
    camera.m[14] += m_eyeShift.z;
}

Vec3 DefaultBipodComp::deployedEyeShift(float facingDegrees, const Mat4& camera) const
{
    Mat4 pitch = Mat4::getIdentity();
    setRotateXDeg(pitch, m_basePitch);
    Mat4 yaw = Mat4::getIdentity();
    setRotateYDeg(yaw, m_baseYaw - facingDegrees);
    Mat4 base = Mat4::getIdentity();
    base.rotMult(pitch, yaw);

    const float distance = clampTo(pivotDistanceNow(), 0.0f, kMaxPivot);
    const float height = clampTo(pivotHeightNow(), -kMaxHeight, kMaxHeight);
    const Vec3 from = footOffset(base, distance, height);
    const Vec3 to = footOffset(camera, distance, height);
    // The snap moves the foot, and the eye with it, along the level aim of the deploy and up.
    const float level = std::sqrt(base.m[8] * base.m[8] + base.m[10] * base.m[10]);
    const float ahead = level > 0.001f ? m_snapForward * m_snapBlend / level : 0.0f;
    m_footPlan = makeVec(from.x + base.m[8] * ahead, from.y + m_snap * m_snapBlend,
                         from.z + base.m[10] * ahead);
    Vec3 shift = makeVec(m_footPlan.x - to.x, m_footPlan.y - to.y, m_footPlan.z - to.z);
    m_zoomTerm = makeVec(0.0f, 0.0f, 0.0f);
    if (lockOn())
    {
        // The eye turns about the hinge, not the foot: the hinge stands the leg height above the
        // foot in the world (the deploy's up), and above it along the view's up in the camera. Not zoomed, the eye
        // sits a little up and back from the sights; the gun stays where it is.
        const float leg = legHeightNow() * m_snapBlend;
        const float upMove = clampTo(g_bipodExperimental.lockEyeUp, 0.0f, 0.3f);
        const float backMove = clampTo(g_bipodExperimental.lockEyeBack, 0.0f, 0.3f);
        const float away = 1.0f - m_zoomBlend;
        m_zoomTerm = makeVec((camera.m[4] * upMove - camera.m[8] * backMove) * away,
                             (camera.m[5] * upMove - camera.m[9] * backMove) * away,
                             (camera.m[6] * upMove - camera.m[10] * backMove) * away);
        // Zero at the deploy (camera == base); later the eye swings on the hinge height.
        shift = makeVec(shift.x + leg * (base.m[4] - camera.m[4]) + m_zoomTerm.x,
                        shift.y + leg * (base.m[5] - camera.m[5]) + m_zoomTerm.y,
                        shift.z + leg * (base.m[6] - camera.m[6]) + m_zoomTerm.z);
    }
    return shift;
}

void DefaultBipodComp::keepEyeClear(IObject* soldier, const Mat4& camera)
{
    // Do not push the eye into a wall: cast from the eye to the shifted eye (plus a margin) against
    // collision meshes and terrain, and shorten the shift to what is clear.
    const float length = std::sqrt(m_eyeShift.x * m_eyeShift.x + m_eyeShift.y * m_eyeShift.y
                                   + m_eyeShift.z * m_eyeShift.z);
    if (!(soldier && length > 0.001f))
    {
        m_clearScale = 1.0f;
        return;
    }
    {
        const Mat4& frame = m_frame;
        const Vec3 eye = toWorld(frame, makeVec(camera.m[12], camera.m[13], camera.m[14]));
        const Vec3 shifted = toWorld(frame, makeVec(camera.m[12] + m_eyeShift.x,
                                                    camera.m[13] + m_eyeShift.y,
                                                    camera.m[14] + m_eyeShift.z));
        const float clearance = clipClearance();
        const float reach = (length + clearance) / length;
        const Vec3 direction = makeVec((shifted.x - eye.x) * reach, (shifted.y - eye.y) * reach,
                                       (shifted.z - eye.z) * reach);
        Vec3 point;
        Vec3 normal;
        float scale = 1.0f;
        if (castRay(soldier, eye, direction, point, normal))
        {
            const float dx = point.x - eye.x;
            const float dy = point.y - eye.y;
            const float dz = point.z - eye.z;
            scale = (std::sqrt(dx * dx + dy * dy + dz * dz) - clearance) / length;
            scale = clampTo(scale, 0.0f, 1.0f);
        }
        if (lockOn())
        {
            // lockModel never shortens the shift: the look is stopped before the eye gets there.
            m_blockHit = scale < 1.0f;
            m_clearScale = 1.0f;
            m_lockEye = toWorld(frame, makeVec(camera.m[12] + m_eyeShift.x, camera.m[13] + m_eyeShift.y,
                                               camera.m[14] + m_eyeShift.z));
            return;
        }
        // clipGuard: the clear part of the shift changes in small steps, so turning the view along
        // a wall or sill does not make the eye (and the body that follows it) jump in one frame.
        // clipGuard 0 keeps the old instant cut.
        if (g_bipodExperimental.clipGuard)
        {
            const float step = 0.08f;
            m_clearScale = clampTo(scale, m_clearScale - step, m_clearScale + step);
            scale = m_clearScale;
        }
        else
            m_clearScale = scale;
        m_eyeShift = makeVec(m_eyeShift.x * scale, m_eyeShift.y * scale, m_eyeShift.z * scale);
    }
}

void DefaultBipodComp::updateBipod(const BipodSoldierState& state, float dt)
{
    if (m_seen && !isFresh(state.tick))
    {
        if (m_deployed)
        {
            tempbipod::left("stale", state.tick);
            leave(m_lastTick + 1, false);
        }
        m_readyTime = 0.0f;
        m_deploying = false;
        m_undeployLeft = 0.0f;
        m_canDeploy = false;
        m_releaseLeft = 0.0f;
        m_eyeShift = makeVec(0.0f, 0.0f, 0.0f);     // the camera no longer holds it
        m_airTime = 0.0f;
        m_seen = false;
    }
    if (m_undeployLeft > 0.0f)
        m_undeployLeft -= dt;
    if (m_releaseLeft > 0.0f)
        m_releaseLeft -= dt;
    // A soldier lying still can read as not grounded for single ticks, differently on client and
    // server. Only a gap longer than the grace time counts as airborne.
    if (state.grounded && m_airTime > 0.0f                  // [TEMP] bipod ground log
        && m_airTime <= g_bipodExperimental.groundGrace)
        tempbipod::groundGap(state.tick, m_airTime, m_deploying);
    m_airTime = state.grounded ? 0.0f : m_airTime + dt;
    const bool airborne = m_airTime > g_bipodExperimental.groundGrace;
    m_stateValid = false;
    const float aimTurn = m_seen ? std::fabs(wrapDegrees(state.aimYaw - m_lastAimYaw)) : 0.0f;
    m_lastAimYaw = state.aimYaw;
    const bool poseChanged = m_seen && state.pose != m_lastPose;
    m_seen = true;
    m_lastTick = state.tick;
    m_lastPose = state.pose;

    IObject* const object = getObject();
    IWeaponObject* const weapon = object
        ? static_cast<IWeaponObject*>(object->queryInterface(IID_IWeaponObject))
        : 0;
    IPlayer* const player = weapon ? weapon->getPlayer() : 0;
#if DEDICATED
    // The state of the last tick; the other clients cannot compute it.
    if (player && !player->getIsAIPlayer())
    {
        publishSettings(state.tick, *player);
        publishBodyPose(state.tick, *player);
        publishNetState(state.tick, *player);
    }
#endif
    // Bots do not deploy: their aiming does not know about the arc.
    if (!player || player->getIsAIPlayer() || !state.soldier)
    {
        if (m_deployed)
            leave(state.tick, false);
        m_autoRedeploy = false;
        m_deploying = false;
        m_undeployLeft = 0.0f;
        m_canDeploy = false;
        updateAnimationMessage();
        return;
    }

#if !DEDICATED
    // Crouch hold: a bipod deployed crouched tells the client's input latch, which keeps "crouch
    // held" on so the key can be released; a new crouch press ducks behind the support.
    if (player == playerManager->getLocalHumanPlayer())
    {
        const bool holding = g_bipodExperimental.crouchHold && m_deployed
            && m_deployPose == SoldierPose_Crouch;
        bipodhold::setEnabled(g_bipodExperimental.crouchHold);
        bipodhold::setJumpSprintLifts(g_bipodExperimental.jumpSprintLifts);
        bipodhold::report(holding);
        while (holding && bipodhold::takeDuckPress())
        {
            m_ducked = !m_ducked;
            tempbipodlimit::crouchHold(state.tick, m_ducked ? "duck" : "unduck");  // [TEMP]
        }
    }
#endif

    const char* blocked = 0;
    if (!state.onFoot)
        blocked = "not on foot";
    else if (state.sprinting
             && (!m_deployed || g_bipodExperimental.jumpSprintLifts || state.disturbed))
        blocked = "sprint";
    else if (state.disturbed)
        blocked = "move input";
    else if (poseChanged || !state.poseSettled)
        blocked = "pose change";
    else if (state.pose != SoldierPose_Stand && state.pose != SoldierPose_Crouch
             && state.pose != SoldierPose_Prone)
        blocked = "pose";

    if (m_deployed)
    {
        const float ease = snapTime();
        m_snapBlend = ease > 0.0f ? clampTo(m_snapBlend + dt / ease, 0.0f, 1.0f) : 1.0f;
        // Experimental duck: deployed standing, a crouch ducks behind the support and standing up
        // again rests the weapon where it was.
        if (bipodExperimentOn(&BipodExperimentalSettings::duck) && m_deployPose == SoldierPose_Stand
            && state.onFoot && !state.sprinting && !state.disturbed
            && (state.pose == SoldierPose_Stand || state.pose == SoldierPose_Crouch))
        {
            const bool ducked = state.pose != SoldierPose_Stand || !state.poseSettled || poseChanged;
            if (m_ducked && !ducked)
                m_snapBlend = 0.0f;             // ease back into the snap
            if (ducked != m_ducked)
                tempbipod::left(ducked ? "duck" : "unduck", state.tick);
            m_ducked = ducked;
            blocked = 0;
        }
        // Experimental turn: prone, pushing past the arc lifts the bipod.
        const bool turned = !blocked && turnRedeployAllowed(m_deployPose)
            && state.tick - m_pushLastTick <= kTurnGapTicks
            && m_pushLastTick - m_pushFirstTick >= g_bipodExperimental.turnPushTicks;
        if (turned)
            blocked = "turn";
        if (!blocked)
        {
            const Vec3 moved = makeVec(state.position.x - m_soldierAt.x,
                                       state.position.y - m_soldierAt.y,
                                       state.position.z - m_soldierAt.z);
            if (moved.x * moved.x + moved.y * moved.y + moved.z * moved.z > kMaxMove * kMaxMove)
                blocked = "moved";
            else if (!isSupportStillThere(state.soldier))
                blocked = "support lost";
        }
        // lockModel changed while deployed: end the deploy cleanly (no jump); it can be made again.
        if (!blocked && m_lockActive != g_bipodExperimental.lockModel)
            blocked = "lock model";
        // lockModel: a start with the eye already in a wall is refused (the deploy is lifted at once).
        if (!blocked && lockOn() && m_blockHit && state.tick - m_deployTick <= 3)
            blocked = "eye blocked at start";
        if (blocked)
        {
            tempbipod::left(blocked, state.tick);
            leave(state.tick, true);
            if (turned)
            {
                m_autoRedeploy = true;
                m_autoTime = 0.0f;
                m_stillTime = 0.0f;
            }
        }
        updateAnimationMessage();
        return;
    }

    m_tempBlocked = blocked ? blocked : airborne ? "not grounded" : 0;      // [TEMP] bipod press log
    if (blocked || airborne)
    {
        if (m_deploying)
            tempbipod::left(blocked ? blocked : "not grounded", state.tick);
        m_readyTime = 0.0f;
        m_deploying = false;
        m_canDeploy = false;
        m_autoRedeploy = false;
        updateAnimationMessage();
        return;
    }
    m_stateValid = true;
    m_lastState = state;

    // Experimental turn: once the view stops, deploy again where it looks now.
    if (m_autoRedeploy && !m_deploying && m_undeployLeft <= 0.0f)
    {
        m_autoTime += dt;
        m_stillTime = aimTurn < kStillDegrees ? m_stillTime + dt : 0.0f;
        if (m_autoTime > kAutoWindow || !turnRedeployAllowed(state.pose))
        {
            m_autoRedeploy = false;
        }
        else if (m_stillTime >= g_bipodExperimental.turnStillTime)
        {
            Vec3 rest;
            float distance = 0.0f;
            if (probeSupport(state, rest, distance, true))
                startDeploying(state.tick, true, "turn");
            else
                m_stillTime = 0.0f;
        }
    }

#if !DEDICATED
    // The HUD hint: probe now and then whether aiming here would deploy.
    if (!m_deploying && m_undeployLeft <= 0.0f && player == playerManager->getLocalHumanPlayer()
        && (state.tick - m_hintTick >= kHintTicks || state.tick < m_hintTick))
    {
        Vec3 spot;
        float distance = 0.0f;
        const bool could = m_canDeploy;                     // [TEMP] bipod hint log
        m_canDeploy = probeSupport(state, spot, distance, false);
        m_sillRest = false;
        if (m_canDeploy && !could)                          // [TEMP] bipod hint log
            tempbipod::hint(object, state.tick, state.pose, state.view, spot);
        m_hintTick = state.tick;
    }
#endif

    // A deploy starts in onAimPress (or the turn redeploy above); here it only runs its time.
    if (m_undeployLeft > 0.0f)
    {
        m_deploying = false;
        m_readyTime = 0.0f;
    }
    else if (m_deploying)
    {
        if (!m_deployNoZoom && weapon->getZoom() < 1)
        {
            tempbipod::left("aim released", state.tick);
            m_deploying = false;
            m_readyTime = 0.0f;
        }
        else
        {
            m_readyTime += dt;
            if (m_readyTime >= m_bipodTemplate->deployTime)
            {
                // Probe again: the aim may have moved during deployTime.
                m_deploying = false;
                m_readyTime = 0.0f;
                Vec3 rest;
                float distance = 0.0f;
                bool found = probeSupport(state, rest, distance, true);
                const char* refusal = found ? deployWindowRefusal(state, rest) : 0;
                // The bipod would stand but the body cannot follow it: lay the gun on the sill.
                if (refusal && !m_sillRest && g_bipodExperimental.sillRest && !state.prone)
                {
                    m_sillRest = true;
                    Vec3 sill;
                    float sillDistance = 0.0f;
                    if (findSupport(state, sill, sillDistance, false)
                        && !deployWindowRefusal(state, sill))
                    {
                        refusal = 0;
                        rest = sill;
                        distance = sillDistance;
                    }
                    else
                        m_sillRest = false;
                }
                if (refusal)
                {
                    tempbipod::refused(refusal, state.tick, state.pose,
                                       makeVec(state.view.m[12], state.view.m[13],
                                               state.view.m[14]));
                }
                else if (found)
                {
                    deploy(state, rest);
                    tempbipod::deployed(object, state.tick, state.pose, state.view, rest,
                                        m_baseYaw, m_basePitch, m_yawArc, distance);
                }
            }
        }
    }
    updateAnimationMessage();
}

// The bipod's support, or else (sillRest) a sill too high for the bipod that the gun itself can
// lie on. m_sillRest tells which was found.
bool DefaultBipodComp::probeSupport(const BipodSoldierState& state, Vec3& rest, float& distance,
                                    bool log)
{
    m_sillRest = false;
    if (findSupport(state, rest, distance, log))
        return true;
    if (!g_bipodExperimental.sillRest || state.prone || !(m_bipodTemplate->pivotDistance > 0.0f))
        return false;
    m_sillRest = true;
    if (findSupport(state, rest, distance, false))
        return true;
    m_sillRest = false;
    return false;
}

bool DefaultBipodComp::findSupport(const BipodSoldierState& state, Vec3& rest, float& distance,
                                   bool log) const
{
    const Vec3 eye = makeVec(state.view.m[12], state.view.m[13], state.view.m[14]);
    const float level = std::sqrt(state.view.m[8] * state.view.m[8]
                                  + state.view.m[10] * state.view.m[10]);
    const char* refused = 0;
    if (-state.aimPitch > m_bipodTemplate->maxPitchUp)
        refused = "aim too high";
    else if (!(level > kMinViewLevel))
        refused = "view too steep";
    if (refused)
    {
        if (log)
            tempbipod::refused(refused, state.tick, state.pose, eye);
        return false;
    }
    const Vec3 forward = makeVec(state.view.m[8] / level, 0.0f, state.view.m[10] / level);
    const Vec3 side = makeVec(forward.z, 0.0f, -forward.x);
    // The clear space is checked along the aim when it points up (over a high ledge), else level:
    // an aim down from the ground would run into it.
    const Vec3 clear = state.view.m[9] > 0.0f
        ? makeVec(state.view.m[8], state.view.m[9], state.view.m[10])
        : forward;

    if (!isRayClear(state.soldier, eye, offsetBy(makeVec(0.0f, 0.0f, 0.0f), clear,
                                                  kOpeningLength)))
    {
        if (log)
            tempbipod::refused("no opening ahead", state.tick, state.pose, eye);
        return false;
    }

    // With a foot, the support must lie inside a ball around it. Without one, anywhere under the
    // eye line.
    const bool footed = m_bipodTemplate->pivotDistance > 0.0f;
    const Vec3 offset = footOffset(
        state.view, clampTo(pivotDistanceNow(), 0.0f, kMaxPivot),
        clampTo(pivotHeightNow(), -kMaxHeight, kMaxHeight));
    const Vec3 foot = makeVec(eye.x + offset.x, eye.y + offset.y, eye.z + offset.z);
    const float radius = clampTo(m_bipodTemplate->footRadius, kMinRadius, kMaxRadius);
    const int count = footed ? kBallCount : kDistanceCount;

    const char* reason = "no surface";
    for (int i = 0; i < count; ++i)
    {
        Vec3 above;                     // where the downward casts start
        float castLength = kCastDown;
        if (footed)
        {
            if (std::fabs(kBall[i]) >= radius)
                continue;
            const float half = std::sqrt(radius * radius - kBall[i] * kBall[i]);
            above = offsetBy(foot, forward, kBall[i]);
            above.y += half;
            castLength = 2.0f * half;
        }
        else
        {
            above = offsetBy(eye, forward, kDistances[i]);
        }
        int found = 0;
        float height = 0.0f;
        for (int s = -1; s <= 1; ++s)
        {
            const Vec3 from = offsetBy(above, side, kWidth * static_cast<float>(s));
            const Vec3 reach = makeVec(from.x - eye.x, from.y - eye.y, from.z - eye.z);
            if (!isRayClear(state.soldier, eye, reach))
                continue;
            Vec3 point;
            Vec3 normal;
            if (!castRay(state.soldier, from, makeVec(0.0f, -castLength, 0.0f), point, normal))
                continue;
            if (normal.y < kMinNormalUp || (!footed && eye.y - point.y < kMinBelowEye))
                continue;
            ++found;
            height += point.y;
        }
        if (found < 2)
            continue;
        const Vec3 candidate = makeVec(above.x, height / static_cast<float>(found), above.z);
        const Vec3 muzzle = makeVec(candidate.x, candidate.y + kMuzzleLift, candidate.z);
        if (!isRayClear(state.soldier, muzzle, offsetBy(makeVec(0.0f, 0.0f, 0.0f), clear,
                                                         kMuzzleLength)))
        {
            reason = "muzzle blocked";
            continue;
        }
        rest = candidate;
        const float dx = candidate.x - eye.x;
        const float dz = candidate.z - eye.z;
        distance = std::sqrt(dx * dx + dz * dz);
        return true;
    }
    if (log)
        tempbipod::refused(reason, state.tick, state.pose, eye);
    return false;
}

bool DefaultBipodComp::isSupportStillThere(IObject* soldier) const
{
    const Vec3 from = makeVec(m_rest.x, m_rest.y + kStayLift, m_rest.z);
    Vec3 point;
    Vec3 normal;
    return castRay(soldier, from, makeVec(0.0f, -kStayCast, 0.0f), point, normal);
}

void DefaultBipodComp::deploy(const BipodSoldierState& state, const Vec3& rest)
{
    m_deployed = true;
    m_deploying = false;
    m_everDeployed = true;
    m_deployTick = state.tick;
    m_baseYaw = state.aimYaw;
    m_basePitch = g_bipodExperimental.startLevel ? 0.0f : state.aimPitch;
    m_yawArc = state.prone ? m_bipodTemplate->yawArcProne : m_bipodTemplate->yawArc;
    m_pitchArc = m_bipodTemplate->pitchArc;
    // The deploy was no higher than maxPitchUp, so the room upwards is never negative.
    m_pitchUp = clampTo(m_bipodTemplate->maxPitchUp + state.aimPitch, 0.0f, m_pitchArc);
    // The switches' limits: degrees from the base view (the level view with startLevel).
    if (g_bipodExperimental.yawLimit >= 0.0f)
        m_yawArc = g_bipodExperimental.yawLimit;
    if (g_bipodExperimental.pitchDownLimit >= 0.0f)
        m_pitchArc = g_bipodExperimental.pitchDownLimit;
    if (g_bipodExperimental.pitchUpLimit >= 0.0f)
        m_pitchUp = g_bipodExperimental.pitchUpLimit;
    else if (g_bipodExperimental.startLevel)
        m_pitchUp = clampTo(m_bipodTemplate->maxPitchUp, 0.0f, m_pitchArc);
    m_soldierAt = state.position;
    m_anchorSet = false;
    m_lockActive = g_bipodExperimental.lockModel;   // [CHOSEN, not recovered] experimental, off
    m_zoomBlend = isZoomedNow() ? 1.0f : 0.0f;
    m_rest = rest;
    m_eyeShift = makeVec(0.0f, 0.0f, 0.0f);
    m_releaseLeft = 0.0f;
    m_ducked = false;
    m_deployPose = state.pose;
    m_pushFirstTick = 0;
    m_pushLastTick = -1000;
    m_autoRedeploy = false;

    computeSnap(state, rest);
    tempbipod::snap(state.tick, m_snap);
    tempbipod::switches(state.tick, g_bipodExperimental.sillSnap, snapTime(),
                        g_bipodExperimental.groundGrace,
                        staysDeployedAfterAds(*m_bipodTemplate), g_bipodExperimental.enabled);
}

// Sill snap: the bipod foot goes to the near edge of the support, or just onto its height when there
// is no edge. Without it the experimental snap only raises or lowers the eye.
void DefaultBipodComp::computeSnap(const BipodSoldierState& state, const Vec3& rest)
{
    m_snap = 0.0f;
    m_snapForward = 0.0f;
    m_snapBlend = 0.0f;
    const bool sill = bipodExperimental().sillSnap;
    const bool heightOnly = bipodExperimentOn(&BipodExperimentalSettings::snap);
    if (!sill && !heightOnly)                       // [TEMP] bipod log: a deploy with the snap off
        tempbipod::sill(state.tick, false, false, 0.0f, 0.0f, rest, rest, rest);
    if (!(m_bipodTemplate->pivotDistance > 0.0f) || (!sill && !heightOnly))
        return;

    const float distance = clampTo(pivotDistanceNow(), 0.0f, kMaxPivot);
    const float height = clampTo(pivotHeightNow(), -kMaxHeight, kMaxHeight);
    const Vec3 offset = footOffset(state.view, distance, height);
    const Vec3 foot = makeVec(state.view.m[12] + offset.x, state.view.m[13] + offset.y,
                              state.view.m[14] + offset.z);
    if (!sill)
    {
        const float limit = clampTo(bipodExperimental().snapMax, 0.0f, 0.3f);
        m_snap = clampTo(rest.y - foot.y, -limit, limit);
        tempbipod::sill(state.tick, false, false, 0.0f, m_snap, foot, rest, rest);   // [TEMP]
        return;
    }

    // findSupport refused a view too steep to have a level direction.
    const float level = std::sqrt(state.view.m[8] * state.view.m[8]
                                  + state.view.m[10] * state.view.m[10]);
    if (!(level > kMinViewLevel))
        return;
    const Vec3 forward = makeVec(state.view.m[8] / level, 0.0f, state.view.m[10] / level);
    Vec3 target = rest;
    Vec3 edge = rest;
    const bool found = findNearEdge(state.soldier, rest, forward, edge);
    if (found)
    {
        target = offsetBy(edge, forward, kEdgeInset);
        m_snapForward = clampTo((target.x - foot.x) * forward.x + (target.z - foot.z) * forward.z,
                                -kSillForward, kSillForward);
    }
    m_snap = clampTo(target.y - foot.y, -kSillUp, kSillUp);
    tempbipod::sill(state.tick, true, found, m_snapForward, m_snap, foot, rest, edge);   // [TEMP]
}

void DefaultBipodComp::leave(int tick, bool undeploy)
{
    m_sillRest = false;
    m_anchorSet = false;
    m_deployed = false;
    m_deploying = false;
    m_leaveTick = tick;
    m_readyTime = 0.0f;
    m_undeployLeft = undeploy ? clampTo(m_bipodTemplate->undeployTime, 0.0f, 5.0f) : 0.0f;
    m_canDeploy = false;
    m_ducked = false;
    m_snap = 0.0f;
    m_snapForward = 0.0f;
    const float ease = snapTime();
    if (undeploy && ease > 0.0f)
    {
        m_releaseShift = m_eyeShift;
        m_releaseTime = ease;
        m_releaseLeft = ease;
    }
    else
    {
        m_eyeShift = makeVec(0.0f, 0.0f, 0.0f);     // what is left in the camera eases out
        m_releaseLeft = 0.0f;
    }
}

DefaultBipodCompTemplate::DefaultBipodCompTemplate()
    : deviationModifier(0.8f)
    , recoilModifier(0.4f)
    , deviationModifierHip(0.9f)
    , recoilModifierHip(0.6f)
    , yawArc(45.0f)
    , yawArcProne(30.0f)
    , pitchArc(20.0f)
    , deployTime(0.4f)
    , pivotDistance(kPivotDistance)
    , pivotHeight(kPivotHeight)
    , footRadius(kFootRadius)
    , maxPitchUp(kMaxPitchUp)
    , startAds(true)
    , stayDeployedAfterAds(false)
    , undeployTime(kUndeployTime)
    , snapTime(kSnapBlendTime)
    , gunFootForward(kGunFootForward)
    , gunFootDown(kGunFootDown)
    , gunCamForward(-99.0f)
    , gunCamUp(-99.0f)
    , legHeight(-1.0f)
    , legPart(-1.0f)
    , legPart2(-1.0f)
    , readyIcon(kReadyIcon)
    , deployedIcon(kDeployedIcon)
    , iconPosX(kIconPosX)
    , iconPosY(kIconPosY)
    , m_poseTemplate(0)
    , m_refCount(1)
{
    if (anim::animationSystemTemplateManager)
        m_poseTemplate = anim::animationSystemTemplateManager->load(kPoseAnimation);
}

DefaultBipodCompTemplate::~DefaultBipodCompTemplate()
{
    if (m_poseTemplate && anim::animationSystemTemplateManager)
        anim::animationSystemTemplateManager->release(m_poseTemplate);
}

void DefaultBipodCompTemplate::addRef() { ++m_refCount; }
int DefaultBipodCompTemplate::getRef() { return m_refCount; }

int DefaultBipodCompTemplate::release()
{
    const int remaining = --m_refCount;
    if (remaining == 0)
        delete this;
    return remaining;
}

void* DefaultBipodCompTemplate::queryInterface(unsigned int iid) const
{
    DefaultBipodCompTemplate* const self = const_cast<DefaultBipodCompTemplate*>(this);
    if (iid == IID_IBase || iid == IID_IObjectTemplateComponent || iid == IID_IWeaponCompTemplate)
        return static_cast<IWeaponCompTemplate*>(self);
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    return 0;
}

unsigned int DefaultBipodCompTemplate::getClassID() const
{
    return CID_DefaultBipodCompTemplate;
}

unsigned int DefaultBipodCompTemplate::getInterfaceID()
{
    return IID_IWeaponBipodCompTemplate;
}

IObjectComponent* DefaultBipodCompTemplate::createComponent()
{
    return new DefaultBipodComp(this);
}

void DefaultBipodCompTemplate::objectCreated(IObject*) {}
void DefaultBipodCompTemplate::objectDestroyed(IObject*) {}
void DefaultBipodCompTemplate::setTemplate(IObjectTemplate*) {}

void* DefaultBipodCompTemplate::queryImplementation(unsigned int classId)
{
    return classId == CID_DefaultBipodCompTemplate ? this : 0;
}

// Writes the authored values back as console script.
bool DefaultBipodCompTemplate::makeScript(io::IStream* stream)
{
    std::ostringstream script;
    writeSetting(script, "deviationModifier", deviationModifier, 0.8f);
    writeSetting(script, "recoilModifier", recoilModifier, 0.4f);
    writeSetting(script, "deviationModifierHip", deviationModifierHip, 0.9f);
    writeSetting(script, "recoilModifierHip", recoilModifierHip, 0.6f);
    writeSetting(script, "yawArc", yawArc, 45.0f);
    writeSetting(script, "yawArcProne", yawArcProne, 30.0f);
    writeSetting(script, "pitchArc", pitchArc, 20.0f);
    writeSetting(script, "deployTime", deployTime, 0.4f);
    writeSetting(script, "pivotDistance", pivotDistance, kPivotDistance);
    writeSetting(script, "pivotHeight", pivotHeight, kPivotHeight);
    writeSetting(script, "footRadius", footRadius, kFootRadius);
    writeSetting(script, "maxPitchUp", maxPitchUp, kMaxPitchUp);
    writeSetting(script, "startAds", startAds, true);
    writeSetting(script, "stayDeployedAfterAds", stayDeployedAfterAds, false);
    writeSetting(script, "undeployTime", undeployTime, kUndeployTime);
    writeSetting(script, "snapTime", snapTime, kSnapBlendTime);
    writeSetting(script, "gunFootForward", gunFootForward, kGunFootForward);
    writeSetting(script, "gunFootDown", gunFootDown, kGunFootDown);
    writeSetting(script, "gunCamForward", gunCamForward, -99.0f);
    writeSetting(script, "gunCamUp", gunCamUp, -99.0f);
    writeSetting(script, "legHeight", legHeight, -1.0f);
    writeSetting(script, "legPart", legPart, -1.0f);
    writeSetting(script, "legPart2", legPart2, -1.0f);
    writeSetting(script, "readyIcon", readyIcon, std::string(kReadyIcon));
    writeSetting(script, "deployedIcon", deployedIcon, std::string(kDeployedIcon));
    writeSetting(script, "iconPosX", iconPosX, kIconPosX);
    writeSetting(script, "iconPosY", iconPosY, kIconPosY);

    const std::string text = script.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.length())) == text.length();
}

} // namespace world
} // namespace hfe
} // namespace dice
