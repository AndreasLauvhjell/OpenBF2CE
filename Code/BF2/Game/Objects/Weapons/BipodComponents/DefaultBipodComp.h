// Path:     [INFERRED] a BipodComponents family beside DeviationComponents.
// Contents: [CHOSEN, not recovered] bipod deploy on ledges, window sills and the ground. Retail
// Battlefield 2 has none. The idea comes from later Battlefield games and Red Orchestra 2; the
// probe, the rules and every tweak line here are this tree's own design.
//
// A weapon can deploy when its template has `ObjectTemplate.createComponent DefaultBipodComp`. A
// human soldier who stands still, has something solid under the barrel and presses aim deploys
// after a short time. A deployed weapon limits the view to an arc, is more accurate and kicks less,
// and may fire even when it is marked fire.onlyFireWhenProne. The weapon template places the bipod
// foot relative to the aimed eye (ahead and below): a support must be inside a ball around that
// point, so the aim pitch decides which ledge heights work, and the view turns about it. Each weapon
// template also names its HUD icons and their position.
//
// Deploy flow: only an aim press at a support starts a deploy (the experimental turn redeploy
// excepted). With bipod.startAds 1 the press also zooms (ADS) and zooming out cancels the deploy or
// lifts the bipod (with bipod.stayDeployedAfterAds 1 zooming out keeps a finished deploy); with
// startAds 0 the press deploys without zooming in, and the next aim press zooms.
// During deployTime and undeployTime the weapon does not fire. The weapon's animation systems get
// message 64 while deploying, 128 while deployed and 256 while undeploying, for a modder's
// MessageTrigger; a weapon without one keeps its normal animation.
//
// Client and server both run the same state machine on the same player input, so no new network
// data is needed. Both load the same tweak lines and therefore need the component class.

#ifndef GAME_OBJECTS_WEAPONS_BIPODCOMPONENTS_DEFAULTBIPODCOMP_H
#define GAME_OBJECTS_WEAPONS_BIPODCOMPONENTS_DEFAULTBIPODCOMP_H

#include <string>
#include <vector>

#include "../../CompTemplateInterfaces.h"
#include "../../WeaponComp.h"
#include "../../../../IO/Console/IConsoleSaveable.h"
#include "../../../../Math/Mat4.h"

namespace dice {
namespace anim { class AnimationSystem; class AnimationSystemTemplate; class Skeleton; }
namespace hfe {
namespace world {

class IPlayer;

class DefaultBipodCompTemplate;
class IObject;

// What the soldier holding the weapon is doing in one input tick.
struct BipodSoldierState
{
    IObject* soldier;
    int tick;               // WorldPref tick count
    int pose;               // SoldierPose
    bool onFoot;            // not seated, swimming or skydiving
    bool grounded;
    bool sprinting;
    bool disturbed;         // movement, jump or prone input
    bool poseSettled;       // no pose change is pending
    bool prone;
    Vec3 position;          // soldier world position
    Mat4 view;              // soldier camera world transform
    float aimYaw;           // degrees: body facing plus side look
    float aimPitch;         // degrees: up/down look
};

// [CHOSEN, not recovered] Experimental bipod features, global for all weapons. Console:
// ObjectTemplate.bipodExperimental 0/1 switches them all; each feature has its own 0/1 under it
// (default 1). sillSnap is not under that switch. Lock, turn and the snaps change the simulation
// (bullets start at the eye), so the server's values count: it sends them all to each client that
// holds a bipod weapon, on a change and every few seconds.
struct BipodExperimentalSettings
{
    bool enabled;       // ObjectTemplate.bipodExperimental (default 1)
    bool snap;          // ObjectTemplate.bipodSnap: the eye moves up/down so the foot sits on the support
    float snapMax;      // ObjectTemplate.bipodSnapMax: largest snap, metres (default 0.15)
    bool lock;          // ObjectTemplate.bipodLock (default 0): deployed, the move keys do nothing
    bool duck;          // ObjectTemplate.bipodDuck: crouch while deployed standing ducks behind cover
    bool turnRedeploy;  // ObjectTemplate.bipodTurnRedeploy: prone, turning past the arc lifts the
                        // bipod and it goes down again when the view stops
    bool sillSnap;      // ObjectTemplate.bipodSillSnap (default 1): deploying moves the eye so the
                        // foot rests at the near edge of the support
    float snapTime;     // openbf2.bipod.snapTime: seconds to ease into and out of the eye shift;
                        // -1 (default) each weapon's own bipod.snapTime
    float groundGrace;  // openbf2.bipod.groundGrace (0.25): seconds not grounded that are ignored
    int stayDeployedAfterAds;   // openbf2.bipod.stayDeployedAfterAds: -1 (default) each weapon's own
                        // bipod.stayDeployedAfterAds, 0/1 the same for all
    // Third-person body of a deployed soldier. Client and server (hit boxes) apply it.
    int pose;           // openbf2.bipod.pose: 0 off, 1 hips and legs of the stationary MG
                        // animation, 2 (default) the whole body of it. Standing and crouched only.
    int bodyFollow;     // openbf2.bipod.bodyFollow: the body follows the eye shift. 0 off,
                        // 1 (default) level, 2 level and height
    float poseBlend;    // openbf2.bipod.poseBlend: -1 (sit) .. 1 (stand) fixed; -2 (default)
                        // follows the height of the gun on the support
    float poseTurn;     // openbf2.bipod.poseTurn: -1 .. 1 fixed turn frame; -2 (default) follows
                        // the look yaw from where the bipod went down
    float poseOffsetY;  // openbf2.bipod.poseOffsetY: metres up, with the animation only
    float poseOffsetZ;  // openbf2.bipod.poseOffsetZ: metres forward, with the animation only
    int gunFit;         // openbf2.bipod.gunFit: 1 (default) puts the third-person gun on the aim
                        // line with its foot on the support and moves the body with it; 0 off
    float gunFootForward;   // openbf2.bipod.gunFootForward: metres from the gun's origin to the
    float gunFootDown;      // bipod foot, ahead and down; -1 (default) each weapon's own
    bool stationaryThirdPerson;     // openbf2.bipod.stationaryThirdPerson (default 1): the
                        // stationary MGs allow the chase views their camera data turns off
    float poseSitHeight;    // openbf2.bipod.poseSitHeight, poseStandHeight: metres, the gun's
    float poseStandHeight;  // height in the soldier's frame with the sit and the stand animation
    bool proneDrop;     // openbf2.bipod.proneDrop (default 0): lying, the gun fit may lower the body
                        // to the aim line; 0 keeps the body where its animation is
    // Round 7: limits of the third-person body and the aim on the support (standing, crouched).
    int fitLimit;       // openbf2.bipod.fitLimit: 0 off, 1 the body moves at most
                        // fitLiftMax up and fitDropMax down for the gun fit, 2 (default) also a hard pitch
                        // window: a look that would take the gun out of it is cut
    float fitLiftMax;   // openbf2.bipod.fitLiftMax, fitDropMax: metres, soldier frame (0.05)
    float fitDropMax;
    float fitSlack;     // openbf2.bipod.fitSlack: metres added to both ends of the window (0.05)
    float soldierHeight;    // openbf2.bipod.soldierHeight: metres (1.80); the sit and stand
                        // heights above scale with it
    float poseBlendCurve;   // openbf2.bipod.poseBlendCurve: 1 (default) linear follow; above 1
                        // pushes the follow toward the sit and stand ends
    int deployCheck;    // openbf2.bipod.deployCheck: 0 off, 1 (default) no deploy when the gun
                        // would lie below the window (the body would sink), 2 also above it
    int turnPushTicks;  // openbf2.bipod.turnPushTicks (8): prone turn redeploy, ticks pushing
                        // past the arc before the bipod lifts
    float turnStillTime;    // openbf2.bipod.turnStillTime (0.3): seconds still before it goes down
    bool crouchHold;    // openbf2.bipod.crouchHold (client only, not sent; default 1): a bipod
                        // deployed crouched stays so with the crouch key released; a new press ducks
    // Round 8: prone, the view pushing at the yaw arc edge (the body stays put, the legs crawl).
    int proneTurnAnim;  // openbf2.bipod.proneTurnAnim: 0 off, 1 (default) the soldier's own prone
                        // turn animation (strafe left/right), 2 trigger messages 1024 (left) and
                        // 2048 (right) on the soldier's animation system for a modder's trigger
    float proneTurnAnimSpeed;   // openbf2.bipod.proneTurnAnimSpeed (1.0): turn value; the playback
                        // speed of the strafe is this divided by the value holder's 1.0
    bool proneTurnAnimFlip;     // openbf2.bipod.proneTurnAnimFlip (0): swaps left and right
    // Round 9: the blend of the stationary MG animation, the aim limits and the fit offsets.
    // poseBlend -3 is the stationary MG's own rule: the look x of its animation system is the
    // pitch of the gun normalised to -1 .. 1 (retail: getRotationalBundleRotation, centre of the
    // pitch range 0, the limits +-1). Here the weights below mix it with the support height.
    float poseBlendPitchWeight;     // openbf2.bipod.poseBlendPitchWeight (0.5), poseBlend -3 only
    float poseBlendHeightWeight;    // openbf2.bipod.poseBlendHeightWeight (0.5), poseBlend -3 only
    float poseBlendPitchRange;      // openbf2.bipod.poseBlendPitchRange (30): degrees of pitch
                                    // (down +) for the full stand (+1); up gives -1 the same way
    float poseBlendHeightRange;     // openbf2.bipod.poseBlendHeightRange (1.5): times the sit to
                                    // stand window for the height term (wider = slower blend)
    float pitchUpLimit;     // openbf2.bipod.pitchUpLimit: degrees up from the deploy level, -1
                            // (default) the weapon's own
    float pitchDownLimit;   // openbf2.bipod.pitchDownLimit: degrees down from it, -1 the weapon's
    float yawLimit;         // openbf2.bipod.yawLimit: degrees to each side, -1 the weapon's own
    bool startLevel;        // openbf2.bipod.startLevel (0): the limits count from the level view,
                            // not from the pitch at the deploy
    float pivotDistanceAdd; // openbf2.bipod.pivotDistanceAdd (0): metres ahead, added to the
    float pivotHeightAdd;   // weapon's pivotDistance; pivotHeightAdd the same up (the snap ball
                            // under the pintle point)
    float gunHeightStand;   // openbf2.bipod.gunHeightStand (0): metres added to the fitted gun's
    float gunHeightCrouch;  // height, deployed standing / crouched (soldier frame, up +)
    float deployMargin;     // openbf2.bipod.deployMargin (0.10): metres the deploy check allows
                            // below the window, on top of fitSlack
    // Round 10: lying, the body no longer slides back with the gun fit; the fit eases in and out.
    float proneMoveMax;     // openbf2.bipod.proneMoveMax (0.30): metres the lying body may move
                            // level for the gun fit (the gun itself goes the whole way); -1 off
    int fitEase;            // openbf2.bipod.fitEase (12): ticks the gun fit takes to come in and to
                            // go out, so lifting the bipod does not snap the body; 0 off
    bool armIk;             // openbf2.bipod.armIk (1): the third-person arms reach for the fitted
                            // gun, so the hands stay on it when the body moves less than the gun
    bool sillRest;          // openbf2.bipod.sillRest (1): where the bipod cannot stand, the gun
                            // itself rests on the support
    float sillRestHeight;   // openbf2.bipod.sillRestHeight (-0.08): the gun's underside from the
                            // aim line, m
    bool netTurn;           // openbf2.sv.bipod.netTurn (1): others see the prone leg crawl
    bool coverAnim;         // openbf2.sv.bipod.coverAnim (1): a deployed soldier who ducks (crouch
                            // press) plays the stationary gun's cover (duck) animation; 0: plain pose
    float coverBlend;       // openbf2.sv.bipod.coverBlend (-2): look x of the cover animation; -2
                            // follows the aim pitch, -1..1 fixed
    float coverOffsetY;     // openbf2.sv.bipod.coverOffsetY (0): metres up for the body in cover
    bool turnAnimStand;     // openbf2.sv.bipod.turnAnimStand (0): deployed standing, the legs of the
                            // stationary gun animation turn with the view yaw (the sideways shuffle)
    bool turnAnimCrouch;    // openbf2.sv.bipod.turnAnimCrouch (0): the same, deployed crouched
    bool clipGuard;         // openbf2.sv.bipod.clipGuard (1): the shifted eye keeps clipGuardRadius
                            // from walls, and a lying body's level move stops that far from them
    float clipGuardRadius;  // openbf2.sv.bipod.clipGuardRadius (0.2): metres of clearance
    bool turnRedeployStand; // openbf2.sv.bipod.turnRedeployStand (0): standing, pushing the view past
                            // the arc lifts the bipod and it goes down again where the view stops
    bool turnRedeployCrouch;// openbf2.sv.bipod.turnRedeployCrouch (0): the same, crouched
    bool jumpSprintLifts;   // openbf2.sv.bipod.jumpSprintLifts (0): 1 = the jump key and the sprint key
                            // lift a deployed bipod; 0 (default) only WASD, prone and the safety ends do
    bool anchorFoot;        // openbf2.sv.bipod.anchorFoot (1): the foot stays on the point it had at the
                            // deploy while the eased pose camera moves; 0 = the old shift only
    bool footLock1p;        // openbf2.bipod.footLock1p (1): first person, the whole skeleton moves so the
                            // gun's foot stands on the deploy's point (zoomed: along the view only)
    bool springHold;        // openbf2.bipod.springHold (1): first person, the camera spring look and move
                            // offsets are off while deployed; the fire kick stays along the gun
    bool openLegs1p;        // openbf2.bipod.openLegs1p (1): first person, the weapon's leg parts are put
                            // in their open rest pose while deployed (needs bipod.legPart)
    bool lockModel;         // EXPERIMENTAL openbf2.sv.bipod.lockModel (0): 1 = the bipod is the master. The
                            // foot is fixed on the support, the gun turns about the hinge at the top of
                            // the legs, the eye follows the gun, the legs stay planted
    float lockSnapTime;     // openbf2.sv.bipod.lockSnapTime (0.15): seconds the snap-in eases, then rigid
    float lockEyeUp;        // openbf2.sv.bipod.lockEyeUp (0.04): not zoomed, the eye is this far up ...
    float lockEyeBack;      // openbf2.sv.bipod.lockEyeBack (0.05): ... and this far back from the sights
};
BipodExperimentalSettings& bipodExperimental();
// True when the experiment is on and the feature in `flag` too.
bool bipodExperimentOn(bool BipodExperimentalSettings::*flag);
// Clearance in metres of the shifted eye and of a lying body from walls (clipGuard widens it).
float clipClearance();
// True when pushing the view past the arc may redeploy the bipod in this pose.
bool turnRedeployAllowed(int pose);

// Runtime face of a weapon's bipod.
class IWeaponBipodComp : public IBase
{
public:
    // Runs the deploy state machine. Call once per live (not replayed) soldier input tick for the
    // active weapon. A component that was not updated for a while starts again undeployed.
    virtual void updateBipod(const BipodSoldierState& state, float dt) = 0;
    // Cuts this tick's look deltas (degrees) so the aim does not leave the deployed arc. `aimYaw`
    // and `aimPitch` are the angles before the deltas. Also valid for replayed input ticks.
    virtual void limitLook(int tick, float aimYaw, float aimPitch, float& yawDelta,
                           float& pitchDelta) const = 0;
    virtual bool isDeployed() const = 0;
    // An aim (zoom) button press, before the zoom component sees it. Returns true when the bipod
    // takes the press, so the weapon must not zoom. `zoomed` is the zoom state before the press.
    virtual bool onAimPress(int tick, bool zoomed) = 0;
    // True while deploying, undeploying or ducked: the weapon must not fire.
    virtual bool blocksFire() const = 0;
    // Experimental lock: true while deployed at `tick` (replayed ticks too); the soldier then drops
    // its move input.
    virtual bool locksMovement(int tick) const = 0;
    // True while deployed at `tick` and the jump key must be ignored (jumpSprintLifts 0): the soldier
    // stays on the ground.
    virtual bool holdsJump(int tick) const = 0;
    // True while not deployed but the support probe would succeed now. Only the client sets it, for
    // the local player, for the HUD hint; aiming is not needed.
    virtual bool canDeploy() const = 0;
    // This weapon's HUD icons: texture names and the top left corner on the 800x600 HUD canvas. The
    // strings belong to the template.
    virtual void getHudIcons(const char*& readyIcon, const char*& deployedIcon, int& x,
                             int& y) const = 0;
    // Factors on the prone deviation modifier and on the recoil force; 1 while not deployed.
    virtual float getDeviationModifier() const = 0;
    virtual float getRecoilModifier() const = 0;
    // The eye turns about the bipod foot while deployed. The soldier camera eases from its
    // last position, so call removeEyeShift on that position before easing and applyEyeShift on the
    // finished camera transform (soldier frame). `facingDegrees` is the body facing. When the deploy
    // ends the last shift stays in the camera and eases out with it. The shift is shortened where it
    // would put the eye into collision geometry; `soldier` places the soldier frame in the world.
    virtual void removeEyeShift(Vec3& cameraPosition) const = 0;
    virtual void applyEyeShift(float facingDegrees, IObject* soldier, Mat4& camera) = 0;
    // Third-person body. Call once per animation update of the active weapon's soldier, with
    // `active` false when the soldier is not drawn in third person on foot. `player` occupies it;
    // `eye` is the unshifted camera position of its pose and `lookYaw`/`lookPitch` its look
    // angles, all in the soldier frame.
    virtual void updateBodyPose(IObject* soldier, IPlayer* player, bool active, int pose,
                                const Vec3& eye, float lookYaw, float lookPitch, float dt) = 0;
    // Puts the deployed animation on the skeleton, after the soldier's own animations.
    virtual void applyBodyPose(anim::Skeleton& skeleton) = 0;
    // How far the body is moved in the soldier frame. False when not at all.
    virtual bool getBodyOffset(Vec3& offset) const = 0;
    // Call after the skeleton's bones are computed. Sets the gun bone (and the parts after it) on
    // the aim line at the support and moves and turns the other bones with it. False when nothing
    // changed.
    virtual bool applyGunFit(anim::Skeleton& skeleton, int gunBone) = 0;
    // First person camera spring: true while the look and move offsets must be dropped (deployed,
    // not ducked, switch on). Client render only.
    virtual bool steadyFirstPerson() const = 0;
    // First person gun, after the 1P skeleton is in soldier space: opens the leg parts and (see the
    // foot lock) moves the whole first person skeleton so the foot stays on the deploy's point.
    // `gunBone` is the first person weapon bone; `camera` the soldier camera (soldier frame).
    virtual void applyFirstPerson(anim::Skeleton& skeleton, int gunBone, const Mat4& camera, float dt) = 0;
    // Prone and pushing the view past the yaw arc: true while it lasts. `look` is the turn value
    // for the soldier's animation system (proneTurnAnim 1), `message` the trigger message to set on
    // it (proneTurnAnim 2); the soldier clears both messages first. Both 0 otherwise.
    virtual bool getProneTurn(IPlayer* player, float& look, unsigned int& message) const = 0;
};

// Client: the server's word that another player's weapon is deployed, with its eye shift in the
// soldier frame. `x` of kBipodNotPosed or more ends it.
const float kBipodNotPosed = 1000.0f;
// `x` of kBipodSetting or more is not a pose: switch number x - kBipodSetting has the value `y`.
const float kBipodSetting = 2000.0f;
// `x` of kBipodState is what else other clients see: `y` the prone turn (-1, 0, +1), `z` 1 while the
// gun rests on a sill without the bipod.
const float kBipodState = 3000.0f;
void setRemoteBipodPose(int playerId, float x, float y, float z);

// The bipod component of a weapon object, or null.
IWeaponBipodComp* findBipodComp(IObject* weapon);
// The same, but null unless the weapon is deployed now.
IWeaponBipodComp* findDeployedBipodComp(IObject* weapon);

class DefaultBipodComp : public WeaponComp, public IWeaponBipodComp
{
public:
    explicit DefaultBipodComp(const DefaultBipodCompTemplate* objectTemplate);
    virtual ~DefaultBipodComp();

    virtual void addRef();
    virtual int getRef();
    virtual int release();
    virtual void* queryInterface(unsigned int iid) const;
    virtual unsigned int getInterfaceID() const;

    virtual void updateBipod(const BipodSoldierState& state, float dt);
    virtual void limitLook(int tick, float aimYaw, float aimPitch, float& yawDelta,
                           float& pitchDelta) const;
    virtual bool isDeployed() const;
    virtual bool onAimPress(int tick, bool zoomed);
    virtual bool blocksFire() const;
    virtual bool locksMovement(int tick) const;
    virtual bool holdsJump(int tick) const;
    virtual bool canDeploy() const;
    virtual void getHudIcons(const char*& readyIcon, const char*& deployedIcon, int& x,
                             int& y) const;
    virtual float getDeviationModifier() const;
    virtual float getRecoilModifier() const;
    virtual void removeEyeShift(Vec3& cameraPosition) const;
    virtual void applyEyeShift(float facingDegrees, IObject* soldier, Mat4& camera);
    virtual void updateBodyPose(IObject* soldier, IPlayer* player, bool active, int pose,
                                const Vec3& eye, float lookYaw, float lookPitch, float dt);
    virtual void applyBodyPose(anim::Skeleton& skeleton);
    virtual bool getBodyOffset(Vec3& offset) const;
    virtual bool applyGunFit(anim::Skeleton& skeleton, int gunBone);
    virtual bool steadyFirstPerson() const;
    virtual void applyFirstPerson(anim::Skeleton& skeleton, int gunBone, const Mat4& camera, float dt);
    virtual bool getProneTurn(IPlayer* player, float& look, unsigned int& message) const;

private:
    // True when the last update is recent enough for the deploy state to still count.
    bool isFresh(int tick) const;
    bool isZoomedNow() const;               // the weapon's sights are up (zoom 1 or more)
    // Looks for a place to rest the bipod; sets `rest` and its horizontal distance from the eye when
    // there is one. `state.aimPitch` is degrees, positive down. `log` writes the [TEMP] refusal line.
    bool findSupport(const BipodSoldierState& state, Vec3& rest, float& distance, bool log) const;
    bool isSupportStillThere(IObject* soldier) const;
    void deploy(const BipodSoldierState& state, const Vec3& rest);
    // `undeploy`: run undeployTime (not for a stale or bot leave).
    void leave(int tick, bool undeploy);
    // The eye shift of a deployed weapon for the camera transform `camera` (soldier frame).
    Vec3 deployedEyeShift(float facingDegrees, const Mat4& camera) const;
    // Shortens m_eyeShift where it would put the eye into collision geometry.
    void keepEyeClear(IObject* soldier, const Mat4& camera);
    // Server: tells the clients that this weapon's body is deployed, or no longer.
    void publishBodyPose(int tick, IPlayer& player);
    void publishNetState(int tick, IPlayer& player);
    bool probeSupport(const BipodSoldierState& state, Vec3& rest, float& distance, bool log);
    // Server: sends the switches to this player's client.
    void publishSettings(int tick, IPlayer& player);
    // Seconds to ease into and out of the eye shift.
    float snapTime() const;
    // Sets m_snap and m_snapForward for a deploy at `rest`.
    void computeSnap(const BipodSoldierState& state, const Vec3& rest);
    // True when `tick` lies in the deployed interval (replayed ticks included).
    bool deployedAt(int tick) const;
    // Starts the deploy time after a support was found. `noZoom`: does not need the weapon zoomed.
    void startDeploying(int tick, bool noZoom, const char* by);
    // Sets the deploy animation message (64, 128, 256 or 512) on the weapon's animation systems.
    void updateAnimationMessage();
    // The height of the fitted gun in the soldier frame for the look pitch `pitchDegrees` (positive
    // down) with the eye at `eyeY` (soldier frame, shift included, so the bipod foot stands where
    // the view looks along `referencePitch`). The eye follows the foot: only the gun's own offset
    // from the foot changes with the pitch. The same on the client and on the server.
    float fitHeightAt(float eyeY, float referencePitch, float pitchDegrees, int pose) const;
    // The pivot of this weapon with the switches' additions, and the pose's gun height addition.
    float pivotDistanceNow() const;
    bool lockOn() const;
    Mat4 plantedLeg(const Mat4& gun) const;  // lockModel: leg part matrix that keeps the deploy heading on the foot
    void plantLegs(anim::Skeleton& skeleton, int gunBone, float weight) const;                    // lockModel is in force for this deploy
    bool lockLookBlocked(float yaw, float pitch) const;    // the eye at this look would be in a wall
    float legHeightNow() const;
    void footData(float& ahead, float& down) const;
    void camGunData(float& forward, float& up) const;
    float pivotHeightNow() const;
    float gunHeightAdd(int pose) const;
    // The deploy check of openbf2.bipod.deployCheck: null when the deploy may go on, else the
    // reason. Also sets the snap of this deploy.
    const char* deployWindowRefusal(const BipodSoldierState& state, const Vec3& rest);

    const DefaultBipodCompTemplate* m_bipodTemplate;
    bool m_seen;            // updated at least once
    int m_lastTick;
    int m_lastPose;
    float m_readyTime;      // seconds of the deploy in progress
    bool m_deploying;       // a support was found; deploys when m_readyTime reaches deployTime
    float m_undeployLeft;   // seconds of undeploy left
    unsigned int m_animationMessage;  // the message now set on the weapon, 0 none
    bool m_stateValid;      // m_lastState is a human, on foot, grounded and still
    BipodSoldierState m_lastState;
    int m_lastPressTick;    // the last aim press seen, so a replayed press is ignored
    bool m_deployNoZoom;    // this deploy runs unzoomed (startAds 0 press, or turn)
    // Experimental features
    bool m_ducked;          // duck: deployed standing, now crouched behind the support
    int m_deployPose;       // pose at the deploy moment
    float m_snap;           // snap: eye height change, metres up
    float m_snapForward;    // sill snap: eye movement along the level deploy aim, metres
    float m_snapBlend;      // 0..1, how much of the snap is applied
    Vec3 m_anchorEye;       // the camera position (soldier frame) of the first deployed frame
    Vec3 m_anchorWorld;     // the same point in the world (the soldier may turn or move under it)
    mutable Vec3 m_footPlan;    // foot minus unshifted eye that the eye shift aims for (soldier frame)
    Vec3 m_footTarget;      // the foot point the deploy fixed, soldier frame of this frame
    Vec3 m_footError;       // what the eye shift could not reach: target minus the foot it gives
    bool m_footTargetValid; // m_footTarget and m_footError hold this frame's values
    bool m_anchorSet;       // m_anchorEye holds a value
    int m_tempAnchorTick;   // [TEMP] bipod anchor log
    Vec3 m_lockApplied;     // the first person foot lock move applied last frame (eased)
    Vec3 m_visibleFoot;     // the first person foot seen this frame, soldier frame
    Vec3 m_lockWanted;      // the move the lock wants this frame, soldier frame
    Mat4 m_frame;           // the soldier frame of this camera update: yaw from facing, position of node
    Vec3 m_lockCam;         // camera position before the shift, soldier frame (lockModel look stop)
    float m_lockFacing;     // facing of that update
    bool m_lockCamValid;
    Vec3 m_lockEye;         // the eye after the shift, world (the last clear position)
    bool m_bodyBlocked;     // lying: the body's level move met a wall this frame (lockModel stops the look)
    bool m_blockHit;        // keepEyeClear found a wall on the way (lockModel does not shorten, it stops the look)
    int m_lockStops;        // [TEMP log] look stops so far
    bool m_lockActive;      // lockModel as it was when this deploy started (a change ends the deploy)
    float m_zoomBlend;      // 0..1, the sights are up (eased, same maths on client and server)
    mutable Vec3 m_zoomTerm;    // the eye offset of not being zoomed, soldier frame
    float m_lastFacing;     // body facing at the last eye shift (degrees)
    float m_hingeError3p;   // [TEMP log] cm
    float m_hingeError1p;
    bool m_lockSeen;        // m_visibleFoot / m_lockWanted hold this frame's values
    float m_legWeight;      // 0..1, the first person legs eased open (deploy / undeploy time)
    float m_clearScale;     // 0..1, how much of the eye shift the wall clearance leaves (eased)
    mutable int m_pushFirstTick;    // turn: first and last tick the view pushed past the yaw arc
    mutable int m_pushLastTick;
    mutable float m_pushSign;       // the side of the last push past the yaw arc, +1 or -1
    bool m_autoRedeploy;    // turn: waiting for the view to stop
    float m_autoTime;
    float m_stillTime;
    float m_lastAimYaw;
    bool m_deployed;
    bool m_everDeployed;
    bool m_canDeploy;       // the last hint probe found a support
    int m_hintTick;         // WorldPref tick of the last hint probe
    int m_deployTick;       // kept after leaving, for replayed input ticks
    int m_leaveTick;
    float m_baseYaw;        // centre of the view arc, degrees
    float m_basePitch;
    float m_yawArc;         // half widths of the view arc, degrees
    float m_pitchArc;       // downwards
    float m_pitchUp;        // upwards; cut by bipod.maxPitchUp
    Vec3 m_soldierAt;       // soldier position when deployed
    Vec3 m_rest;            // the support point
    Vec3 m_eyeShift;        // the pivot shift now in the camera position, soldier frame
    Vec3 m_releaseShift;    // the shift at the lift, eased out over m_releaseTime
    float m_releaseTime;
    float m_releaseLeft;
    float m_airTime;        // seconds the soldier has not been grounded
    const char* m_tempBlocked;      // [TEMP] bipod log: why the last input tick could not deploy
    anim::AnimationSystem* m_poseSystem;    // owned instance of the deployed body animation
    Vec3 m_bodyOffset;      // soldier frame
    bool m_poseActive;      // m_poseSystem is to be applied
    bool m_wasPosed;        // the body was posed on the last update
    float m_turnSmooth;     // the leg-follow turn value as the animation sees it (eased)
    float m_poseYaw;        // look yaw when the body was posed; the turn animation counts from it
    bool m_fitProne;        // the fitted gun is of a prone soldier
    float m_eyeBaseY;       // the pose's camera height, soldier frame, from the last body update
    bool m_eyeBaseValid;
    int m_tempLimitTick;    // [TEMP] bipod limit log
    bool m_tempPosed;       // [TEMP] bipod pose log
    bool m_sillRest;        // the gun itself rests on the support (no bipod under it)
    int m_sentTurn;         // server: the prone turn and sill rest the clients were last told
    bool m_sentSillRest;
    int m_sentStateTick;
    bool m_sentPosed;       // server: what the clients were last told
    int m_sentTick;
    Vec3 m_sentShift;
    std::vector<float> m_sentSettings;      // server: the switches the client was last sent
    int m_settingsTick;
    bool m_fitActive;       // m_fitGun is to be applied
    int m_fitLastApplyTick; // the last tick the fit moved the body (fade out starts there)
    int m_fitStartTick;     // the tick the current fit began (fade in)
    Vec3 m_fadeShift;       // the body move of the last fit, for the fade out
    Mat4 m_fitGun;          // the gun bone on the aim line, soldier frame
    int m_tempFitTick;      // [TEMP] bipod fit log
    int m_tempAnimTick;     // [TEMP] bipod animation log
};

class DefaultBipodCompTemplate : public IWeaponCompTemplate, public io::IConsoleSaveable
{
public:
    DefaultBipodCompTemplate();
    virtual ~DefaultBipodCompTemplate();

    virtual void addRef();
    virtual int getRef();
    virtual int release();
    virtual void* queryInterface(unsigned int iid) const;
    virtual unsigned int getClassID() const;
    virtual unsigned int getInterfaceID();
    virtual IObjectComponent* createComponent();
    virtual void objectCreated(IObject* object);
    virtual void objectDestroyed(IObject* object);
    virtual void setTemplate(IObjectTemplate* objectTemplate);
    virtual void* queryImplementation(unsigned int classId);
    virtual bool makeScript(io::IStream* stream);

    // The authored values; the console properties write them directly.
    float deviationModifier;    // bipod.deviationModifier: factor on the prone devMod
    float recoilModifier;       // bipod.recoilModifier: factor on the recoil force
    float deviationModifierHip; // bipod.deviationModifierHip: the same, deployed and not zoomed
    float recoilModifierHip;    // bipod.recoilModifierHip: the same, deployed and not zoomed
    float yawArc;               // bipod.yawArc: degrees each side on a ledge
    float yawArcProne;          // bipod.yawArcProne: degrees each side when prone
    float pitchArc;             // bipod.pitchArc: degrees up and down
    float deployTime;           // bipod.deployTime: seconds from the aim press to deployed
    // The bipod foot relative to the aimed eye, which is also the view pivot. pivotDistance 0: no
    // foot and no pivot; any support in reach under the eye line is taken.
    float pivotDistance;        // bipod.pivotDistance: metres ahead along the aim
    float pivotHeight;          // bipod.pivotHeight: metres up from the aim line, negative is below
    float footRadius;           // bipod.footRadius: the support must be this close to the foot
    float maxPitchUp;           // bipod.maxPitchUp: no deploy, and no deployed aim, higher (degrees)
    bool startAds;              // bipod.startAds: aim press deploys 1 into ADS, 0 without zoom
    bool stayDeployedAfterAds;  // bipod.stayDeployedAfterAds: 1 zooming out keeps the bipod down
    float undeployTime;         // bipod.undeployTime: seconds without fire or deploy after leaving
    float snapTime;             // bipod.snapTime: seconds to ease into and out of the eye shift
    float gunFootForward;       // bipod.gunFootForward: third-person gun origin to bipod foot,
    float gunFootDown;          // bipod.gunFootDown: metres ahead and down
    float gunCamForward;        // bipod.gunCamForward, gunCamUp: the first person gun origin seen from the
    float gunCamUp;             // camera in the zoom pose (metres), -99 not set; see bipodgeo
    float legHeight;            // bipod.legHeight: foot to hinge (metres), -1 the default 0.25
    float legPart;              // bipod.legPart, legPart2: mesh part index of a leg, -1 none (tool: bipodgeo)
    float legPart2;
    std::string readyIcon;      // bipod.readyIcon: HUD texture while a deploy is possible
    std::string deployedIcon;   // bipod.deployedIcon: HUD texture while deployed
    int iconPosX;               // bipod.iconPosX: left edge of the icon on the 800x600 HUD canvas
    int iconPosY;               // bipod.iconPosY: top edge of the icon

    // The deployed body animation, registered while the weapon loads so the level load reads it.
    anim::AnimationSystemTemplate* getPoseAnimation() const { return m_poseTemplate; }

private:
    anim::AnimationSystemTemplate* m_poseTemplate;
    int m_refCount;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_WEAPONS_BIPODCOMPONENTS_DEFAULTBIPODCOMP_H
