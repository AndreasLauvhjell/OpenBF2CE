#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../../Platform/NumericPolicyCheck.h"
#endif

// Ladder-container occupancy and animation.

#include "LadderContainer.h"
#include "../../GameLogic/CollisionDirectionArithmetic.h"
#include "../../../Platform/X87Compat.h"
#include "ContainerArithmetic.h"
#include "ContainerEntry.h"
#include "LadderUpdateArithmetic.h"

#include "../../../Core/Ids.h"
#include "../../../Animation/BoneAnimation/AnimationSystem.h"
#include "../../../Game/IGameLogic.h"
#include "../../../Math/Mat4.h"
#include "../../../Math/PortableX87.h"
#include "../../../Physics/IPhysicsNode.h"
#include "../../../Physics/IResponsePhysics.h"
#include "../../../Physics/ResponseArithmetic.h"
#include "../../../Scene/Object/ObjectManager.h"
#include "../../../Scene/Object/PlayerManager.h"
#include "../ICameraObject.h"
#include "../IPlayer.h"
#include "../ISoldier.h"
#include "../ObjectLayoutAccess.h"
#include "../TemplateLeaves.h"                    // LadderContainerTemplate lives there
#include "RotationalBundle.h"
#include "Soldier.h"
#if !DEDICATED
#include "../../Main/Game.h"
#endif

#include <cmath>
#include "../../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] shared simulation tick-rate constants

namespace dice {
namespace hfe {
namespace world {

namespace {

template <class T>
T* weakTarget(int* control)
{
    return control
        ? reinterpret_cast<typename WeakPtr<T>::Ctrl*>(control)->target
        : 0;
}

float mappedInput(const io::PlayerInput& input, io::PlayerInputMap index)
{
    const unsigned int bit = static_cast<unsigned int>(index);
    return (input.mappingFlags & (1ULL << bit)) ? input.inputs[bit] : 0.0f;
}

Vec3 getObjectRotation(IObject* object)
{
    const bool hasParent = object_detail::LayoutAccess::parent(object) != 0;
    const Mat4& transform = hasParent
        ? object->getRelativeTransformation()
        : object->getAbsoluteTransformation();
    float z, x, y;
    getRotationZXY(transform, z, x, y);
    Vec3 out = { -y, -x, -z };
    return out;
}

void setObjectRotation(IObject* object, const Vec3& rotation)
{
    const bool hasParent = object_detail::LayoutAccess::parent(object) != 0;
    Mat4 transform = hasParent
        ? object->getRelativeTransformation()
        : object->getAbsoluteTransformation();
    setRotationZXY(transform, -rotation.z, -rotation.y, -rotation.x);
    if (hasParent)
        object->setRelativeTransformation(transform);
    else
        object->setAbsoluteTransformation(transform);
}

void normalizeLikeEngine(Vec3& v)
{
    const float lenSq = v.x * v.x + v.y * v.y + v.z * v.z;
    const float epsilon = 1.1920929e-7f;
    if (std::fabs(lenSq - 1.0f) >= epsilon)
    {
        if (std::fabs(lenSq) >= epsilon)
        {
            const float inv = 1.0f / std::sqrt(lenSq);
            v.x *= inv; v.y *= inv; v.z *= inv;
        }
        else
        {
            v.x = v.y = v.z = 0.0f;
        }
    }
}

} // anonymous namespace

// The constructor - 0x818AB50 (C2), 225 bytes, read in full. PCO ctor, the four vptr writes,
// then the class's own sheet: refcount 1, everything else zero, Object::updateFlags(0x1008, 0).
LadderContainer::LadderContainer(const LadderContainerTemplate* objectTemplate)
    : PlayerControlObject(objectTemplate)
{
    m_refCount2 = 1;                             // +0x3BC
    m_ladder = 0;                                // +0x3C0
    m_action = 0.0f;
    m_throttle = 0.0f;
    _dword3CC = _dword3D0 = _dword3D4 = 0;
    m_exitType = LadderExitNone;
    _dword3DC = _dword3E0 = _dword3E4 = 0;
    m_exitRotation.x = m_exitRotation.y = m_exitRotation.z = 0.0f;
    m_force = 0.0f;                              // +0x3F4
    m_skidding = m_climbingUp = m_climbingDown = m_justExited = false;
    Object::updateFlags(0x1008, 0);
}

// vptr restores + the base chain.
// BF2.exe 0x005C1F60; dedicated PE 0x0059E8E0; ELF D0 0x0818ADB0.
LadderContainer::~LadderContainer() {}

void LadderContainer::addRef()  { ++m_refCount2; }
int  LadderContainer::getRef()  { return m_refCount2; }
int  LadderContainer::release()
{
    const int r = --m_refCount2;
    if (r == 0) delete this;
    return r;
}

// byte-identical dispatch to the base's table, re-emitted by GCC; forwarding reproduces it.
void* LadderContainer::queryInterface(unsigned int iid) const
{
    return PlayerControlObject::queryInterface(iid);
}

// a ladder ignores collisions outright.
bool LadderContainer::handleCollision(IObject*, const Vec3&, const Vec3&, const Vec3&,
                                      int, int, CollisionFaceInfo*, CollisionFaceInfo*)
{
    return false;
}

// the ladder replicates through its occupant: the occupying soldier's networkable, or 0.
// The read walks m_occupyingObject's +0x04 target and uses IObject::getNetworkable.
io::INetworkable* LadderContainer::getNetworkable() const
{
    IObject* occupant = weakTarget<IObject>(m_occupyingObject);
    return occupant ? occupant->getNetworkable() : 0;
}

// calls the supplied player's free-camera predicate and discards the answer.
void LadderContainer::handleMessage(TemplateMessage, IPlayer* player, bool)
{
    if (player)
        player->getFreeCameraEnabled();
}

// empty, as shipped: a ladder never builds a networkable of its own.
void LadderContainer::initNetworkableComp() {}

// . The ladder mount is deliberately a second entry point: the ordinary
// enter() virtual above refuses the request, while Ladder::attachSoldier calls this slot directly.
bool LadderContainer::_enter(IPlayer* player)
{
    IObject* vehicle = player->getVehicle();
    IPlayerControlObject* vehiclePco = static_cast<IPlayerControlObject*>(
        vehicle->queryInterface(IID_IPlayerControlObject));

    const Vec3& vehiclePosition = vehicle->getAbsolutePosition();
    const Vec3& ladderPosition = m_ladder->getAbsolutePosition();
    m_ladder->getLadderHeight();                         // shipped dead call

    const float lower = m_ladder->getAbsoluteBottom() + *ladder_detail::ladderBottomMarginal;
    const float dropped = vehiclePosition.y - 1.0f;
    const float top = m_ladder->getAbsoluteTop();
    const float upper = dropped > top ? top : dropped;
    const float snappedY = upper > lower ? upper : lower;
    const float relativeY = snappedY - ladderPosition.y;

    ICameraObject* activeCamera = vehiclePco->getActiveCamera();
    IObject* activeCameraObject = static_cast<IObject*>(
        activeCamera->queryInterface(IID_IObject));
    Vec3 savedRotation = { 0.0f, 0.0f, 0.0f };
    if (activeCameraObject)
#if DEDICATED && !defined(_MSC_VER)
        savedRotation=container_entry::cameraRotation(activeCameraObject);
#else
        savedRotation = getObjectRotation(activeCameraObject);
#endif
    const CameraViewMode savedViewMode = activeCamera->getViewMode();

    vehiclePco->onEnter(this);
    const bool entered = PlayerControlObject::enter(player);

#if DEDICATED && !defined(_MSC_VER)
    Vec3 position=container_arithmetic::ladderPosition(ladderPosition,relativeY);
#else
    Vec3 position = { ladderPosition.x, ladderPosition.y + relativeY, ladderPosition.z };
#endif
    setAbsolutePosition(position);

    IObject* occupant = weakTarget<IObject>(m_occupyingObject);
    if (occupant)
    {
        occupant->updateFlags(0, 1);
        updateFlags(0x800, 0);

        IPhysicsNode* physicsNode = static_cast<IPhysicsNode*>(
#if DEDICATED && !defined(_MSC_VER)
            object_detail::LayoutAccess::physicsNode(weakTarget<IObject>(m_occupyingObject)));
#else
            object_detail::LayoutAccess::physicsNode(occupant));
#endif
        physicsNode->reset(true);

        IResponsePhysics* response = static_cast<IResponsePhysics*>(
#if DEDICATED && !defined(_MSC_VER)
            object_detail::LayoutAccess::responsePhysics(weakTarget<IObject>(m_occupyingObject)));
#else
            object_detail::LayoutAccess::responsePhysics(occupant));
#endif
        response->reset();
#if DEDICATED && !defined(_MSC_VER)
        response=static_cast<IResponsePhysics*>(object_detail::LayoutAccess::responsePhysics(weakTarget<IObject>(m_occupyingObject)));
#endif
        const Vec3 stop = { 0.0f, 0.0f, 0.0f };
        response->setSurfacePositionalSpeed(stop);
    }

    // Retail repeats getCamera rather than caching it. Keep that observable walk and the exact
    // pitch-only restoration: yaw and roll become zero on the ladder camera.
    if (getCamera())
    {
        IObject* cameraObject = getCamera();
        ICameraObject* camera = static_cast<ICameraObject*>(
            cameraObject->queryInterface(IID_ICameraObject));
        camera->setViewMode(savedViewMode, 0, false);

        Vec3 rotation = { 0.0f, savedRotation.y, 0.0f };
#if DEDICATED && !defined(_MSC_VER)
        container_entry::setCameraRotation(getCamera(),rotation);
#else
        setObjectRotation(getCamera(), rotation);
#endif
        static_cast<RotationalBundle*>(getCamera())->setCurrentRotation(rotation);
    }

    return entered;
}

// empty gate, as shipped. Ladder::attachSoldier calls the separate _enter slot directly.
bool LadderContainer::enter(IPlayer*) { return false; }

// detach the occupying soldier from the ladder, if both exist.
void LadderContainer::exit()
{
    IObject* occupant = weakTarget<IObject>(m_occupyingObject);
    if (occupant && m_ladder)
        m_ladder->detachSoldier(static_cast<ISoldier*>(static_cast<Soldier*>(occupant)));
}

// . This assumes a live occupant and both physics components, just as the
// shipped body does; callers only reach it while the soldier is attached.
void LadderContainer::_exit()
{
    IObject* occupant = weakTarget<IObject>(m_occupyingObject);
    IPlayerControlObject* occupantPco = static_cast<IPlayerControlObject*>(
        occupant->queryInterface(IID_IPlayerControlObject));

    PlayerControlObject::exit();
    occupantPco->onExit();
    m_skidding = false;

    IPhysicsNode* physicsNode = static_cast<IPhysicsNode*>(
        object_detail::LayoutAccess::physicsNode(occupant));
    physicsNode->reset(true);
    IResponsePhysics* response = static_cast<IResponsePhysics*>(
        object_detail::LayoutAccess::responsePhysics(occupant));
    response->reset();
    m_justExited = true;
}

bool LadderContainer::isAllowedToExit() { return false; }            // , as shipped

// the occupying soldier's team (vcall +0xE8 on the soldier), else 0.
int LadderContainer::getTeam()
{
    IPlayer* occupant = weakTarget<IPlayer>(m_occupyingPlayer);
    return occupant ? occupant->getTeam() : 0;
}

Vec3* LadderContainer::getExitRotation()
{
    return &m_exitRotation;
}

// . The interface contract always succeeds, even with a null ladder.
bool LadderContainer::getExitPosition(Vec3& out)
{
    out = _getExitPosition(m_ladder, getAbsolutePosition(), m_exitType);
    return true;
}

// . Exit type values and the unusual unconditional +1.01 Y lift (for every
// non-null ladder, including an unknown type) are common to both shipped ports.
Vec3 LadderContainer::_getExitPosition(Ladder* ladder, const Vec3& input, LadderExitType type)
{
    if (!ladder)
        return input;

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0818C240..0818C4D4: position snapshot, live normalization, stored exit then Y bias.
    using namespace response_arithmetic;
    const Vec3 ladderPosition=ladder->getAbsolutePosition();
    const Mat4& transform=ladder->getAbsoluteTransformation();
    Vec3 forward{transform.m[8],transform.m[9],transform.m[10]};
    forward=collision_direction_arithmetic::normal(forward);
    Vec3 out{};
    switch (type) {
    case LadderExitNone: out=input; break;
    case LadderExitTop: {
        out=ladderPosition; out.y=ladder->getAbsoluteTop();
        const Vector step=times(load(forward),wide(*ladder_detail::ladderTopExitOffset));
        stored(step); out=stored(plus(load(out),step)); break;
    }
    case LadderExitBottom: {
        out=ladderPosition; out.y=ladder->getAbsoluteBottom();
        const Vector step=times(load(forward),wide(*ladder_detail::ladderExitOffset));
        stored(step); out=stored(minus(load(out),step)); break;
    }
    case LadderExitSide: {
        const Vec3 position=input;
        const Vector step=times(load(forward),wide(*ladder_detail::ladderExitOffset));
        stored(step); out=stored(minus(load(position),step)); break;
    }
    }
    out.y=store(add(wide(out.y),wide(1.01f)));
    return out;
#else
    Vec3 out = { 0.0f, 0.0f, 0.0f };
    const Vec3& ladderPosition = ladder->getAbsolutePosition();
    const Mat4& transform = ladder->getAbsoluteTransformation();
    Vec3 forward = { transform.m[8], transform.m[9], transform.m[10] };
    normalizeLikeEngine(forward);

    switch (type)
    {
    case LadderExitNone:
        out = input;
        break;
    case LadderExitTop:
        out.x = ladderPosition.x + forward.x * *ladder_detail::ladderTopExitOffset;
        out.y = ladder->getAbsoluteTop() + forward.y * *ladder_detail::ladderTopExitOffset;
        out.z = ladderPosition.z + forward.z * *ladder_detail::ladderTopExitOffset;
        break;
    case LadderExitBottom:
        out.x = ladderPosition.x - forward.x * *ladder_detail::ladderExitOffset;
        out.y = ladder->getAbsoluteBottom() - forward.y * *ladder_detail::ladderExitOffset;
        out.z = ladderPosition.z - forward.z * *ladder_detail::ladderExitOffset;
        break;
    case LadderExitSide:
        out.x = input.x - forward.x * *ladder_detail::ladderExitOffset;
        out.y = input.y - forward.y * *ladder_detail::ladderExitOffset;
        out.z = input.z - forward.z * *ladder_detail::ladderExitOffset;
        break;
    }

    out.y += 1.01f;
    return out;
#endif
}

// First child answering ICameraObject, walking the sibling chain.
// BF2.exe 0x005DA1C0, folded with the other two container getCamera methods.
IObject* LadderContainer::getCamera()
{
    IObject* walk = getChild();
    while (walk)
    {
        if (walk->queryInterface(world::IID_ICameraObject))
            return walk;
        walk = object_detail::LayoutAccess::sibling(walk);
    }
    return 0;
}

// . The soldier receives a forced flags=0 update first, then every child
// input object receives the caller's flags. Sprint while descending latches the four-times skid.
void LadderContainer::handlePlayerInput(IPlayer* player, const io::PlayerInput& input,
                                        float deltaTime, unsigned int flags)
{
    IObject* occupant = weakTarget<IObject>(m_occupyingObject);
    if (occupant)
        occupant->handlePlayerInput(player, input, deltaTime, 0);

    for (std::list<IObject*>::iterator it = m_playerInputObjects.begin();
         it != m_playerInputObjects.end(); ++it)
        (*it)->handlePlayerInput(player, input, deltaTime, flags);

    m_action = mappedInput(input, io::PIAction);

    const bool sprint = mappedInput(input, io::PISprint) > 0.5f;
    const bool alternateSprint = mappedInput(input, io::PIAltSprint) != 0.0f;
    if ((sprint || alternateSprint) && !isGettingOff() && m_climbingDown)
        m_skidding = true;

    float throttle = mappedInput(input, io::PIThrottle);
    if (throttle < -1.0f)
        throttle = -1.0f;
    else if (throttle > 1.0f)
        throttle = 1.0f;
    m_throttle = m_skidding ? *ladder_detail::ladderSkidSpeedMod : throttle;
}

// . The movement axis is the transform's second row (m[4..6]); the camera
// animation below deliberately uses the third. The limit-detach path continues into the collision
// test after destroy(true), matching retail's queued-destruction lifetime.
void LadderContainer::handleUpdate(float deltaTime, unsigned int flags)
{
    if (!m_ladder)
        return;

    PlayerControlObject::handleUpdate(deltaTime, flags);
#if !DEDICATED
    // BF2.exe 0x5C3514..0x5C3525: client animation belongs to the visual phase.
    if (isDedicated())
#endif
    updateClimbAnimation(deltaTime);

    IObject* occupant = weakTarget<IObject>(m_occupyingObject);
    m_justExited = false;

    ICameraObject* activeCamera = getActiveCamera();
    IObject* cameraObject = static_cast<IObject*>(activeCamera->queryInterface(IID_IObject));

    IPlayer* occupantPlayer = weakTarget<IPlayer>(m_occupyingPlayer);
    if (!gameLogic->isServer() && occupantPlayer != playerManager->getLocalHumanPlayer())
        return;

    if (m_action != 0.0f)
    {
        m_exitType = LadderExitSide;
        if (canSoldierExit())
        {
            m_ladder->detachSoldier(occupant
                ? static_cast<ISoldier*>(static_cast<Soldier*>(occupant)) : 0);
            return;
        }
    }

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0818B7D0..0818B847 uses the absolute camera transform unconditionally.
    float cameraZ,cameraX,cameraY;
    getRotationZXY(cameraObject->getAbsoluteTransformation(),cameraZ,cameraX,cameraY);
    const Vec3 cameraRotation={-cameraY,-cameraX,-cameraZ};
#else
    const Vec3 cameraRotation = getObjectRotation(cameraObject);
#endif
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0818B84D..0818B858: unordered selects the downward direction too.
    const float climbDirection = !bf2x87::greater(bf2x87::wide(*ladder_detail::ladderDownAngleLimit),
        bf2x87::wide(cameraRotation.y)) ? -1.0f : 1.0f;
#else
    const float climbDirection = cameraRotation.y >= *ladder_detail::ladderDownAngleLimit
        ? -1.0f : 1.0f;
#endif
    const float directedThrottle = climbDirection * m_throttle;
    m_climbingUp = directedThrottle > 0.0f;
    m_climbingDown = directedThrottle < 0.0f;

    m_ladder->getAbsolutePosition();                  // two shipped dead getter calls
    getAbsolutePosition();

    const float speedModifier = isGettingOff()
        ? *ladder_detail::ladderGetoffSpeedMod : 1.0f;
    Mat4 next = getAbsoluteTransformation();
    const float motionDirection = m_skidding ? -1.0f : climbDirection;

    if (m_throttle != 0.0f)
    {
        // [CHOSEN, not recovered] Retail is ladder-climb-speed-mod x deltaTime x 30.0f (ELF 0x818B6A0): the
        // cvar is metres per 30 Hz tick turned into a per-second speed. The tick-rate refactor had routed
        // the literal 30 through ticksPerSecondF(), so a soldier climbed 4x faster at 120 Hz. The retail
        // constant restores 1.35 m/s at every rate (bit-identical at 30 Hz).
#if DEDICATED && !defined(_MSC_VER)
        using ladder_update_arithmetic::climb;
        next.m[12]=climb(next.m[12],next.m[4],m_throttle,motionDirection,*ladder_detail::ladderClimbSpeedMod,deltaTime,speedModifier);
        next.m[13]=climb(next.m[13],next.m[5],m_throttle,motionDirection,*ladder_detail::ladderClimbSpeedMod,deltaTime,speedModifier);
        next.m[14]=climb(next.m[14],next.m[6],m_throttle,motionDirection,*ladder_detail::ladderClimbSpeedMod,deltaTime,speedModifier);
#else
        const float distance = m_throttle * motionDirection
            * *ladder_detail::ladderClimbSpeedMod * deltaTime * tickrate::kRetailTicksPerSecondF * speedModifier;
        next.m[12] += next.m[4] * distance;
        next.m[13] += next.m[5] * distance;
        next.m[14] += next.m[6] * distance;
#endif
    }

    if (m_force != 0.0f)
    {
#if DEDICATED && !defined(_MSC_VER)
        using ladder_update_arithmetic::force;
        const float pushScale = tickrate::isRetailRate() ? 1.0f : tickrate::retailTickScale();   // [CHOSEN]
        next.m[12]=force(next.m[12],next.m[4],m_force,pushScale);
        next.m[13]=force(next.m[13],next.m[5],m_force,pushScale);
        next.m[14]=force(next.m[14],next.m[6],m_force,pushScale);
        m_force=ladder_update_arithmetic::decay(m_force,pushScale);
#else
        // [CHOSEN, not recovered] The push (0.0005 x force) and its decay (5 per call) are per-tick amounts
        // tuned at 30 Hz; off retail both are scaled by 30 / rate so the push lasts as long and moves as
        // far as at 30 Hz.
        const float pushScale = tickrate::isRetailRate() ? 1.0f : tickrate::retailTickScale();
        const float forceScale = m_force * 0.00050000002f * pushScale;
        next.m[12] += next.m[4] * forceScale;
        next.m[13] += next.m[5] * forceScale;
        next.m[14] += next.m[6] * forceScale;

        if (m_force > 0.0f)
        {
            m_force -= 5.0f * pushScale;
            if (m_force < 1.0f)
                m_force = 0.0f;
        }
        else
        {
            m_force += 5.0f * pushScale;
            if (m_force > -1.0f)
                m_force = 0.0f;
        }
#endif
    }

    const LadderExitType limit = m_ladder->checkLimits(
        next, m_climbingUp, m_climbingDown || m_skidding);
    if (limit != LadderExitNone)
    {
        m_exitType = limit;
        if (!canSoldierExit())
            return;
        m_ladder->detachSoldier(occupant
            ? static_cast<ISoldier*>(static_cast<Soldier*>(occupant)) : 0);
    }

    const int collision = m_ladder->checkCollision(next, this);
    if (collision == 0)
    {
        setAbsoluteTransformation(next);
        return;
    }

    if (collision == 1)
    {
        m_exitType = LadderExitSide;
        if (canSoldierExit())
            m_ladder->detachSoldier(occupant
                ? static_cast<ISoldier*>(static_cast<Soldier*>(occupant)) : 0);
    }
}

// . A detached container performs neither animation nor base visual work.
void LadderContainer::handleVisualUpdate(float deltaTime, float interpolation)
{
    if (!m_ladder)
        return;
#if !DEDICATED
    // BF2.exe 0x5C3920..0x5C3937: keep both consecutive calls on non-dedicated clients.
    if (!isDedicated())
        updateClimbAnimation(deltaTime);
#endif
    updateClimbAnimation(deltaTime);
    SimpleObject::handleVisualUpdate(deltaTime, interpolation);
}

// BF2.exe 0x5C3250; dedicated PE 0x59DBC0; ELF 0x0818BDE0.
// Trigger-message bits 1/2 select climbing/get-off. One cycle spans two rungs;
// wrapping occurs only above one, preserving a phase of exactly one.
// The result selects a pose: ELF BundlePlayer::applyAnimationOnSkeleton 0x0833DAD5
// multiplies force time by animation length. No hand/bone offset is written here.
void LadderContainer::updateClimbAnimation(float)
{
    if (!m_activeAnimationSystem)
        return;

    float phase;
    if (isGettingOff())
    {
        m_activeAnimationSystem->clearTriggerMessage(1);
        m_activeAnimationSystem->setTriggerMessage(2);
        const float top = m_ladder->getAbsoluteTop();
        phase = bf2x87::store(bf2x87::sub(1.0f,
            bf2x87::div(bf2x87::sub(top, getAbsolutePosition().y),
                *ladder_detail::ladderSoldierStartGetoff)));
    }
    else
    {
        m_activeAnimationSystem->clearTriggerMessage(2);
        m_activeAnimationSystem->setTriggerMessage(1);
        const Vec3& position = getAbsolutePosition();
        const float bottom = m_ladder->getAbsoluteBottomReal();
        const float step = *ladder_detail::ladderStepSize;
        // BF2.exe 0x5C331B; dedicated PE 0x59DC8B; ELF 0x0818BEF2: step + step.
        const bf2x87::Real climbPhase = bf2x87::div(bf2x87::sub(position.y, bottom),
            bf2x87::add(step, step));
        phase = bf2x87::store(climbPhase);
        if (climbPhase > bf2x87::wide(1.0f))
        {
#if !DEDICATED || defined(_WIN32)
            // PE reloads the float spill for floor; ELF passes the unstored quotient as double.
            const double whole = std::floor(static_cast<double>(phase));
#else
            const double whole = std::floor(bf2x87::storeDouble(climbPhase));
#endif
            phase = bf2x87::store(bf2x87::sub(phase, static_cast<float>(whole)));
        }
    }
    m_activeAnimationSystem->setForceTime(phase);
}

// . Near the top, add an ease-in displacement along the ladder's third
// transform row. Below that band, return false without touching the caller's output matrix.
bool LadderContainer::applyCameraAnimation(const Mat4& input, Mat4& output)
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0818C064..0818C0D5 snapshots the transform before the top query.
    using namespace bf2x87;
    const Mat4 ladderTransform = getAbsoluteTransformation();
    const float y = ladderTransform.m[13];
    const Real start = sub(wide(m_ladder->getAbsoluteTop()),
        wide(*ladder_detail::ladderSoldierStartGetoff));
    if (!quietGreater(wide(y), start)) // ELF 0818C0F6/0818C0FA: ordered JA.
        return false;
#else
    const Mat4& ladderTransform = getAbsoluteTransformation();
    const float y = ladderTransform.m[13];
    const float start = m_ladder->getAbsoluteTop()
        - *ladder_detail::ladderSoldierStartGetoff;
    if (y <= start)
        return false;
#endif

    output = input;
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0818C1A9 repeats the query; neither subtraction spills before 0818C1B8.
    const float distance = store(sub(wide(y), sub(wide(m_ladder->getAbsoluteTop()),
        wide(*ladder_detail::ladderSoldierStartGetoff))));
    // ELF 0818C1BB..0818C21E: multiply each direction component before
    // applying the camera offset; both sets of scratch stores are non-popping.
    const Real factor = sub(wide(1), libCosf(distance)); // ELF calls 0818C1BB
    const Real x = mul(wide(ladderTransform.m[8]), factor);
    const Real yOffset = mul(wide(ladderTransform.m[9]), factor);
    const Real z = mul(wide(ladderTransform.m[10]), factor);
    const Real scale = wide(*ladder_detail::ladderEndCameraOffset);
    output.m[12] = store(add(mul(x, scale), wide(output.m[12])));
    output.m[13] = store(add(mul(yOffset, scale), wide(output.m[13])));
    output.m[14] = store(add(mul(z, scale), wide(output.m[14])));
#else
    const float distance = y - start;
    const float factor = (1.0f - std::cos(distance)) * *ladder_detail::ladderEndCameraOffset;
    output.m[12] += ladderTransform.m[8] * factor;
    output.m[13] += ladderTransform.m[9] * factor;
    output.m[14] += ladderTransform.m[10] * factor;
#endif
    return true;
}

// . A non-positive configured band disables the transition entirely.
bool LadderContainer::isGettingOff()
{
#if DEDICATED && !defined(_MSC_VER)
    // ELF 0818C54F..0818C59C queries the transform before the configured-band gate.
    using namespace bf2x87;
    const Mat4& transform=getAbsoluteTransformation();
    if (!greater(wide(*ladder_detail::ladderSoldierStartGetoff),wide(0))) return false;
    const Real top=wide(m_ladder->getAbsoluteTop());
    return greater(wide(transform.m[13]),sub(top,wide(*ladder_detail::ladderSoldierStartGetoff)));
#else
    if (*ladder_detail::ladderSoldierStartGetoff <= 0.0f)
        return false;
    return getAbsoluteTransformation().m[13]
        > m_ladder->getAbsoluteTop() - *ladder_detail::ladderSoldierStartGetoff;
#endif
}

// . Build the exact prospective standing transform and ask the occupant's
// ISoldier interface. No other pose is attempted.
bool LadderContainer::canSoldierExit()
{
    IObject* occupant = weakTarget<IObject>(m_occupyingObject);
    if (!occupant)
        return false;

    Mat4 transform = Mat4::getIdentity();
    Vec3* rotation = getExitRotation();
    setRotationZXY(transform, -rotation->z, -rotation->y, -rotation->x);
    const Vec3 exitPosition = _getExitPosition(
        m_ladder, getAbsolutePosition(), m_exitType);
    transform.m[12] = exitPosition.x;
    transform.m[13] = exitPosition.y;
    transform.m[14] = exitPosition.z;

#if DEDICATED && !defined(_MSC_VER)
    // ELF 0818C68B reloads the weak target after the transform callbacks.
    occupant=weakTarget<IObject>(m_occupyingObject);
#endif
    ISoldier* soldier = static_cast<ISoldier*>(occupant->queryInterface(IID_ISoldier));
    if (!soldier)
        return false;
    return soldier->testIfValidTransformation(SoldierPose_Stand, transform, true);
}

// the accumulator, clamped to [-30, +30] exactly as the fp sequence lands.
void LadderContainer::addForce(float force)
{
#if DEDICATED && !defined(_MSC_VER)
    container_arithmetic::addForce(m_force,force);
#else
    float f = m_force + force;
    if (f >= -30.0f)
    {
        if (f > 30.0f)
            f = 30.0f;
    }
    else
    {
        f = -30.0f;
    }
    m_force = f;
#endif
}

bool LadderContainer::allowEnterOtherVehicle() { return true; }

} // namespace world
} // namespace hfe
} // namespace dice
