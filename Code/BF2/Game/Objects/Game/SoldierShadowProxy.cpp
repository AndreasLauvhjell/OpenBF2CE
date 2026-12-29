// [CHOSEN, not recovered] OpenBF2 extension, console openbf2.shadows.ownSoldier (default 0).
//
// Retail excludes the local first-person soldier from the directional shadow draw list (RendDX9
// 0x10166190), and in first person the soldier is presented with geom 0 (arms), the first-person
// skeleton and the first-person animation system (BF2.exe 0x61F630). So a visible own shadow needs
// a third-person stand-in: separate geometry instances of the soldier body and the carried kit,
// a private third-person skeleton and private animation-system instances. The live soldier, its
// collision skeleton and its third-person animation system are never written, because a listen
// server uses the latter two for hit detection.
//
// Not covered: the held weapon's shadow, vehicle seats, and the occupied vehicle's own shadow.

#include "SoldierShadowProxy.h"

#if !DEDICATED

#include "Soldier.h"
#include "SoldierTemplate.h"
#include "Kit.h"

#include "../../../Animation/BoneAnimation/AnimationSystem.h"
#include "../../../Animation/BoneAnimation/Skeleton.h"
#include "../../../Core/ClassManager.h"
#include "../../../Core/ConsoleObjectMacro.h"
#include "../../../Core/IBase.h"
#include "../../../Core/Ids.h"
#include "../../../Core/Mt/MtSwitches.h"          // waitForDraw
#include "../../../Core/SmartItf.h"
#include "../../../Geom/IGeometryTemplate.h"
#include "../../../Math/Mat4.h"
#include "../../../Math/Vec3.h"
#include "../../../Scene/Object/PlayerManager.h"
#include "../../Utility/Vars.h"
#include "../GeometryPartAccess.h"
#include "../IAnimatedBundle.h"
#include "../ICameraObject.h"
#include "../IPlayer.h"
#include "../ObjectLayoutAccess.h"

#include <atomic>
#include <cmath>
#include <vector>

namespace dice {
namespace hfe {
namespace world {

namespace {

typedef object_detail::LayoutAccess L;

// Visual updates the shadow pass keeps the stand-in alive after its last request.
const int kRequestLifetime = 4;
// Third-person geometry of a soldier mesh.
const int kThirdPersonGeom = 1;
// Skeleton bones that carry the look pitch (spine 11..13, head 47, and 74 counter-rotated).
const int kSpineBones[3] = { 11, 12, 13 };
const int kHeadBone = 47;
const int kCounterBone = 74;

struct ProxyGeometry
{
    void* templ;      // borrowed IGeometryTemplate the instance was made from
    void* instance;   // owned
};

// The third-person movement inputs the live soldier fed its animation system this tick.
struct ProxyMotion
{
    Vec3  movement;
    Vec3  rotation;
    float speed;
    bool  syncItemMovement;
};

struct ShadowProxy
{
    const Soldier* owner;
    anim::Skeleton* skeleton;
    anim::IAnimationSystem* soldierSystem;
    anim::IAnimationSystem* itemSystem;
    anim::AnimationSystemTemplate* itemSystemTemplate;
    ProxyGeometry body;
    ProxyGeometry kit;
    Mat4 kitTransform;            // a copy: the kit can be dropped or destroyed while the stand-in is still offered
    ProxyMotion motion;
    const Soldier* motionOwner;
    int requested;
    bool ready;
};

ShadowProxy g_proxy;              // one local soldier; zero-initialised
bool g_ownShadowEnabled = false;
// openbf2.gfx.enhanced.ownBodyShadow: the renderer asks for the stand-in on its own (collectForced), without the console property above. Set by the draw thread, cleared
// by the game thread when the renderer has not asked for kRequestLifetime visual updates. Read each tick for every soldier, so keep the test cheap.
std::atomic<bool> g_forced(false);

inline bool standInWanted() { return g_ownShadowEnabled || g_forced.load(std::memory_order_relaxed); }

// Game thread. The draw thread can still hold what collectCasters gave it for the frame before (openbf2.mt.render), so it has to leave
// that frame first. Only when the body, the kit or the held item changes, and when the soldier goes; no wait when no draw runs.
void waitBeforeRelease()
{
    ::dice::hfe::mt::waitForDraw();
}

void releaseGeometry(ProxyGeometry& geometry)
{
    if (geometry.instance)
        waitBeforeRelease();
    if (geometry.instance)
        static_cast<IBase*>(geometry.instance)->release();
    geometry.instance = 0;
    geometry.templ = 0;
}

// Keeps `slot` an instance of the same template as `source`. Returns the instance or null.
void* matchGeometry(ProxyGeometry& slot, void* source)
{
    void* const templ = source ? geometry_part::getTemplate(source) : 0;
    if (templ != slot.templ)
    {
        releaseGeometry(slot);
        if (templ)
        {
            slot.instance = static_cast<geom::IGeometryTemplate*>(templ)->createInstance();
            if (slot.instance)
                slot.templ = templ;
        }
    }
    return slot.instance;
}

void releaseItemSystem()
{
    delete g_proxy.itemSystem;
    g_proxy.itemSystem = 0;
    g_proxy.itemSystemTemplate = 0;
}

void releaseProxy()
{
    g_proxy.ready = false;
    if (g_proxy.skeleton || g_proxy.body.instance || g_proxy.kit.instance)
        waitBeforeRelease();                                  // the geometry reads the bones of the skeleton
    releaseGeometry(g_proxy.body);
    releaseGeometry(g_proxy.kit);
    releaseItemSystem();
    delete g_proxy.soldierSystem;
    g_proxy.soldierSystem = 0;
    delete g_proxy.skeleton;
    g_proxy.skeleton = 0;
    g_proxy.owner = 0;
}

unsigned int collectCasters(const void* soldierObject, void** out, unsigned int capacity)
{
    if (!g_ownShadowEnabled)
        return 0;
    g_proxy.requested = kRequestLifetime;
    if (!g_proxy.ready || !g_proxy.owner
        || static_cast<const IObject*>(g_proxy.owner) != soldierObject)
        return 0;

    unsigned int count = 0;
    if (g_proxy.body.instance && count < capacity)
        out[count++] = g_proxy.body.instance;
    if (g_proxy.kit.instance && count < capacity)
        out[count++] = g_proxy.kit.instance;
    return count;
}

// Same stand-in for the picture of things of dx12-enhanced (EnhancedOwnBodyShadow.cpp). Works with the console property off.
unsigned int collectCastersForced(const void* soldierObject, void** out, unsigned int capacity)
{
    g_forced.store(true, std::memory_order_relaxed);
    g_proxy.requested = kRequestLifetime;
    if (!g_proxy.ready || !g_proxy.owner
        || static_cast<const IObject*>(g_proxy.owner) != soldierObject)
        return 0;

    unsigned int count = 0;
    if (g_proxy.body.instance && count < capacity)
        out[count++] = g_proxy.body.instance;
    if (g_proxy.kit.instance && count < capacity)
        out[count++] = g_proxy.kit.instance;
    return count;
}

openbf2::SoldierShadowService g_service = { &collectCasters, &collectCastersForced };
bool g_serviceRegistered = false;

// The renderer finds the service by name, so it must exist before anybody sets the console property. Called from the first soldier tick of the client.
void ensureServiceRegistered()
{
    if (g_serviceRegistered || !classManager)
        return;
    waitBeforeRelease();                                      // the draw thread looks names up in the same map
    classManager->registerSimpleSingleton(openbf2::soldierShadowServiceName, &g_service);
    g_serviceRegistered = true;
}

bool getOwnSoldierShadow()
{
    return g_ownShadowEnabled;
}

void setOwnSoldierShadow(bool enabled)
{
    ensureServiceRegistered();
    g_ownShadowEnabled = enabled;
    if (!enabled)
        releaseProxy();
}

void setBoneOverrideMatrix(anim::Skeleton& skeleton, int boneIndex, const Mat4& matrix)
{
    if (boneIndex >= skeleton.m_boneCount)
        return;
    anim::Skeleton::Bone& bone = skeleton.m_bones[boneIndex];
    if (!bone.m_override)
        bone.m_override = new Mat4;
    *bone.m_override = matrix;
}

// The pitch part of Soldier::updateThirdPersonAnimations, without head-look state, random idle
// looks or IK, so it has no side effects on the live soldier.
void applyLookPitch(anim::Skeleton& skeleton, const Mat4& soldier, const Mat4& camera, bool prone)
{
    float pitchSin = soldier.m[5] * camera.m[9] + soldier.m[4] * camera.m[8]
                   + soldier.m[6] * camera.m[10];
    if (pitchSin < -1.0f) pitchSin = -1.0f; else if (pitchSin > 1.0f) pitchSin = 1.0f;
    float pitch = std::asin(pitchSin) * -57.295776f;

    static float* const lookUp = Vars::getFloat("soldier-lookUp", -70.0f);
    static float* const lookDown = Vars::getFloat("soldier-lookDown", 70.0f);
    static float* const proneLookUp = Vars::getFloat("soldier-proneLookUp", -30.0f);
    static float* const proneLookDown = Vars::getFloat("soldier-proneLookDown", 5.0f);
    const float up = prone ? *proneLookUp : *lookUp;
    const float down = prone ? *proneLookDown : *lookDown;
    if (up > pitch)
        pitch = up;
    else if (pitch > down)
        pitch = down;

    const float quarter = pitch * 0.25f;
    Mat4 rotation = Mat4::getIdentity();
    setRotateXDeg(rotation, quarter);
    for (int i = 0; i < 3; ++i)
        setBoneOverrideMatrix(skeleton, kSpineBones[i], rotation);
    setBoneOverrideMatrix(skeleton, kHeadBone, rotation);
    setRotateXDeg(rotation, -quarter);
    setBoneOverrideMatrix(skeleton, kCounterBone, rotation);
}

} // anonymous namespace

void Soldier::captureShadowProxyMotion(const Vec3& movement, float speed, const Vec3& rotation,
                                       bool syncItemMovement)
{
    ensureServiceRegistered();
    if (!standInWanted() || !playerManager)
        return;
    IPlayer* const local = playerManager->getLocalHumanPlayer();
    if (!local || getOccupingPlayer() != local)
        return;
    g_proxy.motionOwner = this;
    g_proxy.motion.movement = movement;
    g_proxy.motion.rotation = rotation;
    g_proxy.motion.speed = speed;
    g_proxy.motion.syncItemMovement = syncItemMovement;
}

void Soldier::releaseShadowProxy()
{
    if (g_proxy.motionOwner == this)
        g_proxy.motionOwner = 0;
    if (g_proxy.owner == this)
        releaseProxy();
}

void Soldier::updateShadowProxy(float dt)
{
    if (!standInWanted() || !playerManager)
        return;
    IPlayer* const local = playerManager->getLocalHumanPlayer();
    if (!local || getOccupingPlayer() != local)
        return;

    // Nothing is animated unless the shadow pass asked recently (shadows off costs nothing).
    if (g_proxy.requested <= 0)
    {
        g_proxy.ready = false;
        g_forced.store(false, std::memory_order_relaxed);     // the renderer stopped asking
        return;
    }
    --g_proxy.requested;

    void* const geometry = L::geometry(this);
    if (m_ragDoll || m_characterMode != 0 || !local->hasFirstPersonView()
        || local->getVehicle() != static_cast<IObject*>(this)
        || !geometry || !m_animationSystem3P || !m_soldierTemplate->getSkeleton3P()
        || g_proxy.motionOwner != this)
    {
        g_proxy.ready = false;
        return;
    }

    if (g_proxy.owner != this)
    {
        releaseProxy();
        g_proxy.owner = this;
        g_proxy.skeleton = new anim::Skeleton();
        *g_proxy.skeleton = *m_soldierTemplate->getSkeleton3P();
        g_proxy.soldierSystem = m_animationSystem3P->getTemplate()->makeInstance();
    }

    void* const body = matchGeometry(g_proxy.body, geometry);
    if (!body || geometry_part::getSubgeomCount(body) <= kThirdPersonGeom)
    {
        g_proxy.ready = false;
        return;
    }

    // The carried kit keeps its live geom selection; its live instance is not drawn in 1P.
    void* const liveKit = m_kit ? L::geometry(m_kit) : 0;
    void* const kit = matchGeometry(g_proxy.kit, liveKit);

    // The held item's third-person system shapes the arms around the weapon.
    anim::IAnimationSystem* liveItemSystem = 0;
    IObject* const item = getItem(m_activeItemIndex);
    if (item && (item->getFlags() & 1u) == 0)
    {
        IAnimatedBundle* const bundle =
            static_cast<IAnimatedBundle*>(item->queryInterface(IID_IAnimatedBundle));
        if (bundle)
        {
            bundle->setActiveAnimationSystem(1);
            liveItemSystem =
                static_cast<anim::IAnimationSystem*>(bundle->getActiveAnimationSystem());
            bundle->setActiveAnimationSystem(m_characterMode);
        }
    }
    anim::AnimationSystemTemplate* const itemTemplate =
        liveItemSystem ? liveItemSystem->getTemplate() : 0;
    if (itemTemplate != g_proxy.itemSystemTemplate)
    {
        releaseItemSystem();
        if (itemTemplate)
        {
            g_proxy.itemSystem = itemTemplate->makeInstance();
            g_proxy.itemSystemTemplate = itemTemplate;
        }
    }

    // Same order as Soldier::updateAnimationSystems. The null object passed to update()
    // suppresses animation sound and effect events.
    const ProxyMotion& motion = g_proxy.motion;
    anim::IAnimationSystem* const soldierSystem = g_proxy.soldierSystem;
    soldierSystem->setTriggerMovement(dt, motion.movement, motion.speed, motion.rotation);
    soldierSystem->setTriggerPose(static_cast<unsigned int>(m_pose));
    if (g_proxy.itemSystem)
    {
        static_cast<anim::AnimationSystem*>(g_proxy.itemSystem)->mirrorTriggerMessages(
            *static_cast<const anim::AnimationSystem*>(liveItemSystem));
        soldierSystem->copyStateToSystem(g_proxy.itemSystem, true);
        if (motion.syncItemMovement)
            g_proxy.itemSystem->syncMovementAnimations(soldierSystem);
        else
            g_proxy.itemSystem->setTriggerMovement(dt, Vec3::getZero(), 0.0f, Vec3::getZero());
        g_proxy.itemSystem->update(0, dt);
    }
    soldierSystem->update(0, dt);

    anim::Skeleton& skeleton = *g_proxy.skeleton;
    soldierSystem->applyOnSkeleton(&skeleton, false);
    if (g_proxy.itemSystem)
        g_proxy.itemSystem->applyOnSkeleton(&skeleton, false);
    soldierSystem->applyOnSkeleton(&skeleton, true);

    if (ICameraObject* const camera = getSoldierCamera())
    {
        IObject* const cameraObject = static_cast<IObject*>(camera->queryInterface(IID_IObject));
        if (cameraObject)
            applyLookPitch(skeleton, getAbsoluteTransformation(),
                           cameraObject->getAbsoluteTransformation(), m_pose == 2);
    }

    Mat4 root = Mat4::getIdentity();
    root.m[13] = -1.0f;
    skeleton.transform(&root, -1);

    const Mat4* const transform = geometry_part::getGeometryTransform(geometry);
    geometry_part::setSubgeom(body, kThirdPersonGeom);
    geometry_part::setGeometryTransform(body, transform);
    geometry_part::setBoneTransforms(body, skeleton.m_transforms, skeleton.m_boneCount);
    if (kit)
    {
        const int geom = geometry_part::getSubgeom(liveKit);
        if (geom < geometry_part::getSubgeomCount(kit))
            geometry_part::setSubgeom(kit, geom);
        g_proxy.kitTransform = *geometry_part::getGeometryTransform(liveKit);
        geometry_part::setGeometryTransform(kit, &g_proxy.kitTransform);
        geometry_part::setBoneTransforms(kit, skeleton.m_transforms, skeleton.m_boneCount);
    }
    g_proxy.ready = true;
}

namespace {
const char* const kSoldierShadowConsoleTag = "world.objTemplGame";
} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("shadows.ownSoldier", bool, true, getOwnSoldierShadow(),
                              setOwnSoldierShadow, kSoldierShadowConsoleTag)

} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
