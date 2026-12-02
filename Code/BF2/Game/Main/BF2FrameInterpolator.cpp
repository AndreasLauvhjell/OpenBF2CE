// Client transform snapshots and temporary render interpolation.

#include "BF2FrameInterpolator.h"
#include "../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] shared simulation tick-rate constants

#include <cmath>                            // std::fabs - the 4.0f teleport guard
#include <vector>

#if !DEDICATED
#include "BF2Console.h"
#include "BF2Engine.h"
#include "BF2ClientSeams.h"                 // hudManager (ds:0xA10890)
#include "../../Menu/BF2HudManager.h"       // hasActiveMenu (+0x30)
#endif
#include "DrawnTransforms.h"                // [CHOSEN, not recovered] openbf2.effects.bloodSync

#include "../../Core/ClassManager.h"
#include "../../Core/Debug.h"               // the two DebugTypeError sites in update
#include "../../Core/IBase.h"
#include "../../Core/Ids.h"
#include "../../IO/Input/Input.h"           // io::IInputDeviceManager / IAdvancedInputDevice
#include "../../Math/Mat4.h"
#include "../../Math/Quat.h"                // fromMat / slerp / toMat - the interpolation itself
#include "../../RendMisc/IRenderView.h"     // dx9rend::IRenderView - the frustum the visible set comes from
#include "../../RendMisc/IRenderer.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/ObjectPredicator.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../IGameLogic.h"
#include "../Objects/ICameraObject.h"
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/ISoldier.h"

#if !DEDICATED
#ifndef NOMINMAX
#define NOMINMAX                            // JobPool.h includes windows.h
#endif
#include "../../Core/Mt/JobPool.h"          // openbf2.mt.interpJobs
#include "../../Core/WeakPtr.h"
#include "../../Scene/Object/InterpolatedPose.h"   // openbf2.mt.interpFast
#include "../Objects/ObjectLayoutAccess.h"
#endif

namespace dice {
namespace hfe {

extern ClassManager* classManager;          // Core/Globals.cpp; PE ds:0x9FF960
#if !DEDICATED
extern BF2Engine*    bf2Engine;             // Core/Globals.cpp; PE ds:0x986F48

namespace io { extern IBase* inputDeviceManager; }   // Core/Globals.cpp; PE ds:0x9FFCB0
#endif

namespace {

// : the shared float clamp, upper bound tested first, then the lower bound. Same body as the
// copies in Game/GameServerSettings.cpp and Game/Objects/Game/Engine.cpp; the retail image has one
// out-of-line helper and every caller reaches it.
inline float clampFloat(float value, float low, float high)
{
    float result = value;
    if (value >= high) result = high;
    if (result < low) return low;
    return result;
}

// : three floats, `out = a; out += (b - a) * t`, component by component. Writes the
// translation row of the interpolated matrix; `out` is `&Mat4::m[12]` at the one call site.
void lerpTranslation(float* out, const float* a, const float* b, float t)
{
    out[0] = a[0];
    out[1] = a[1];
    out[2] = a[2];
    out[0] = (b[0] - out[0]) * t + out[0];
    out[1] = (b[1] - out[1]) * t + out[1];
    out[2] = (b[2] - out[2]) * t + out[2];
}

// The attested __FILE__ the two Debug() sites carry.
#if DEDICATED
const char kSourcePath[] = "Game/Main/BF2FrameInterpolator.cpp";
#else
const char kSourcePath[] = "C:\\dice\\Projects\\BF2Branches\\Patch_1_50\\Code\\BF2\\Game\\Main\\BF2FrameInterpolator.cpp";
#endif

} // namespace

// BF2.exe 0x45BF10; ELF 0x0813C450/0x0813C4A0. The constructor writes a byte at +0, zeroes +4/+8, then
// default-constructs both vectors (their three pointer words are zero; each VC7.1 allocator word is
// left to its empty allocator). Member initialisation preserves those source-level operations while
// allowing the native compiler's STL representation to differ from retail VC7.1.
BF2FrameInterpolator::BF2FrameInterpolator()
    : m_enabled(true)
    , m_ticks(0)
    , m_fraction(0.0f)
    , m_objects()
    , m_entries()
{
}

#if !DEDICATED
// [CHOSEN, not recovered] openbf2.mt.interpJobs: the walk over the visible objects only records what to blend; the
// job pool computes the matrices and the game thread applies them in the walk order. The walk reads the transforms of
// parentless objects (absolute) and parented ones (relative); a set on another object changes neither.
namespace {

struct InterpTask
{
    world::IObject* object;
    const Mat4*     previous;
    Mat4            current;
    Mat4            out;
};
std::vector<InterpTask> s_interpTasks;
bool                    s_interpCollect = false;    // game thread only

void interpBlend(const Mat4& previous, const Mat4& current, float fraction, Mat4& out)
{
    out = Mat4::getIdentity();
    Quat from = { 0.0f, 0.0f, 0.0f, 1.0f };
    from.fromMat(previous);                                 //  on the snapshot
    Quat to = { 0.0f, 0.0f, 0.0f, 1.0f };
    to.fromMat(current);                                    // : zero, then 0x6D9050
    Quat blended = { 0.0f, 0.0f, 0.0f, 1.0f };
    blended.slerp(from, to, fraction);
    blended.toMat(out);
    lerpTranslation(&out.m[12], &previous.m[12], &current.m[12], fraction);
}

void interpApply(world::IObject* object, const Mat4& out)
{
    if (object->getParent())
        object->setRelativeTransformation(out);             // +0xE8
    else
        object->setAbsoluteTransformation(out);             // +0x88
}

void interpJob(void* context, unsigned begin, unsigned end)
{
    const float fraction = *static_cast<const float*>(context);
    for (unsigned i = begin; i < end; ++i)
    {
        InterpTask& task = s_interpTasks[i];
        interpBlend(*task.previous, task.current, fraction, task.out);
    }
}

void interpFlush(float fraction)
{
    s_interpCollect = false;
    const unsigned count = static_cast<unsigned>(s_interpTasks.size());
    if (count >= 32)
        ::dice::hfe::mt::sharedParallelFor(count, 16, interpJob, &fraction, "job: interpolation");
    else
        interpJob(&fraction, 0, count);
    for (unsigned i = 0; i < count; ++i)
        interpApply(s_interpTasks[i].object, s_interpTasks[i].out);
    s_interpTasks.resize(0);
}

// [CHOSEN, not recovered] openbf2.mt.interpFast (client). Three savings over the loop of interpolate():
// 1. No frustum query. Only an object that update() found before the last tick has a snapshot of that tick, so the list
//    is made there. An object that came into view after it is drawn at its simulation pose until the next tick; with the
//    query it was blended from an old snapshot, or not at all when it had none.
// 2. One job per object tree does the whole work: the walk, the maths and the new poses. A job touches its own tree only.
// 3. The poses do not queue the objects for the grid (setInterpolatedPose).
// Not in a process that also simulates the server: the grid pass tells the AI that an object has moved.
typedef world::object_detail::LayoutAccess Access;

struct TreePose
{
    world::IObject* object;
    Mat4            simulation;     // what postRender puts back
    Mat4            drawn;
    bool            serial;         // setInterpolatedPose refused: the game thread calls the ordinary setter
};

struct TreeWork
{
    world::IObject*         root;
    WeakPtr<world::IObject> alive;      // game thread only
    std::vector<TreePose>   poses;
};

// Game thread only: the objects of the last update(). Never freed: the handles would go back to the allocator at exit.
std::vector<WeakPtr<world::IObject> >& s_snapshotRoots = *new std::vector<WeakPtr<world::IObject> >;
std::vector<TreeWork>                 s_trees;              // kept for their memory; the first s_treeCount are in use
unsigned                              s_treeCount = 0;

bool interpFastOn()
{
    using namespace ::dice::hfe::mt;
    return value(InterpFast) != 0 && onGameThread() && !table().localServer;
}

// The same walk and the same tests as BF2FrameInterpolator::interpolateObject.
void poseTree(world::IObject* object, float fraction, std::vector<TreePose>& poses)
{
    for (world::IObject* current = object; current != 0; current = current->getSibling())
    {
        const unsigned int classId = current->getTemplate()->getClassID();
        if (!current->getChild() && !current->getSibling() && !Access::geometry(current)
            && classId != world::CID_CameraTemplate && classId != world::CID_FreeCameraTemplate)
            return;

        const bool parented = current->getParent() != 0;
        const bool eligible = !parented || classId == world::CID_SoldierTemplate
            || const_cast<world::IObjectTemplate*>(current->getTemplate())
                   ->queryImplementation(world::CID_RotationalBundleTemplate) != 0;
        const Mat4* const previous = eligible ? Access::interpolationTransformation(current) : 0;
        if (previous)
        {
            const Mat4& simulation = parented ? current->getRelativeTransformation()
                                              : current->getAbsoluteTransformation();
            if (std::fabs(simulation.m[13] - previous->m[13]) < 4.0f)
            {
                poses.push_back(TreePose());
                TreePose& pose = poses.back();
                pose.object = current;
                pose.simulation = simulation;
                interpBlend(*previous, pose.simulation, fraction, pose.drawn);
                pose.serial = !world::setInterpolatedPose(current, pose.drawn);
            }
        }

        poseTree(current->getChild(), fraction, poses);
    }
}

void poseTreesJob(void* context, unsigned begin, unsigned end)
{
    const float fraction = *static_cast<const float*>(context);
    for (unsigned i = begin; i < end; ++i)
        poseTree(s_trees[i].root, fraction, s_trees[i].poses);
}

void restoreTreesJob(void*, unsigned begin, unsigned end)
{
    for (unsigned i = begin; i < end; ++i)
    {
        std::vector<TreePose>& poses = s_trees[i].poses;
        for (std::vector<TreePose>::iterator it = poses.begin(); it != poses.end(); ++it)
            it->serial = !world::setInterpolatedPose(it->object, it->simulation);
    }
}

void runTrees(::dice::hfe::mt::JobPool::RangeFn fn, void* context)
{
    if (s_treeCount >= 8 && ::dice::hfe::mt::sharedPoolWorkers() > 0)
        ::dice::hfe::mt::sharedParallelFor(s_treeCount, 4, fn, context, "job: interpolation trees");
    else
        fn(context, 0, s_treeCount);
}

void poseSnapshotRoots(const world::IObject* localVehicleRoot, float fraction)
{
    const unsigned int wanted = world::IObject::OFIsVisible | world::IObject::OFHasMobilePhysics
                              | world::IObject::OFIsRootParent;
    s_treeCount = 0;
    for (std::vector<WeakPtr<world::IObject> >::const_iterator it = s_snapshotRoots.begin();
         it != s_snapshotRoots.end(); ++it)
    {
        world::IObject* const root = it->get();
        if (!root || root == localVehicleRoot || root->isObjectDestroyed()
            || (root->getFlags() & (wanted | world::IObject::OFIsDisabled)) != wanted)
            continue;
        if (s_treeCount == s_trees.size())
            s_trees.push_back(TreeWork());
        s_trees[s_treeCount].root = root;
        s_trees[s_treeCount].alive = *it;
        s_trees[s_treeCount].poses.clear();
        ++s_treeCount;
    }
    runTrees(poseTreesJob, &fraction);
    for (unsigned i = 0; i < s_treeCount; ++i)
        for (std::vector<TreePose>::const_iterator it = s_trees[i].poses.begin(); it != s_trees[i].poses.end(); ++it)
            if (it->serial)
                interpApply(it->object, it->drawn);
}

void restoreSnapshotRoots()
{
    if (!s_treeCount)
        return;
    // An object that a tick put on the destroy list while a draw was in flight is parked in its pool by renderFrame, after the
    // pose and before this. The park sets the pose itself and may free children: leave such a tree alone.
    for (unsigned i = 0; i < s_treeCount; ++i)
    {
        const world::IObject* const root = s_trees[i].alive.get();
        if (!root || (root->getFlags() & world::IObject::OFIsDisabled) != 0)
            s_trees[i].poses.clear();
    }
    runTrees(restoreTreesJob, 0);
    for (unsigned i = 0; i < s_treeCount; ++i)
        for (std::vector<TreePose>::const_iterator it = s_trees[i].poses.begin(); it != s_trees[i].poses.end(); ++it)
            if (it->serial)
                interpApply(it->object, it->simulation);
    s_treeCount = 0;
}

} // namespace

// Interpolates the visible scene between simulation ticks, then the local vehicle and camera.
// Requires initialized rendering, object/player managers, game logic and input services.
// Only the optional player, vehicle, camera parent, Falcon device, console and HUD are null-checked.
void BF2FrameInterpolator::interpolate(double exactTime, double prevTickTime)
{
    if (!m_enabled)
        return;

    // : a std::string temporary built on the stack and destroyed immediately after the call.
    dx9rend::IRenderer* renderer =
        static_cast<dx9rend::IRenderer*>(classManager->getSingleton("Renderer"));

    // : the fraction is zero unless a positive tick count says otherwise, then clamped
    // slightly outside [0,1] so a frame that runs a little early or late still extrapolates.
    float fraction = 0.0f;
    if (m_ticks > 0)
    {
        if (tickrate::isRetailRate())
        {
            // retail: both times as float (the caller's `fstp dword ptr` narrowing), float division
            const float exact = static_cast<float>(exactTime);
            const float prevTick = static_cast<float>(prevTickTime);
            fraction = (exact - prevTick) / (m_ticks * tickrate::tickSeconds());          // ds:0x89D7C8, the 30 Hz tick
        }
        else
        {
            // [CHOSEN, not recovered] float32 game time loses about 0.25 ms after an hour (more later),
            // 3 % of a 120 Hz tick against 0.7 % of a 30 Hz one: the difference is taken in double.
            fraction = static_cast<float>((exactTime - prevTickTime) / (m_ticks * tickrate::tickSecondsD()));
        }
    }
    fraction = clampFloat(fraction, -0.1f, 1.1f);
    m_fraction = fraction;                              // `fst`/`fstp` pair: local and member both get it

    // : the object the local player is riding, resolved to its root so the vehicle arm
    // below can exclude it from the generic loop and drive it separately.
    world::IObject* localVehicleRoot = 0;
    world::IPlayer* localPlayer = world::playerManager->getLocalHumanPlayer();
    if (localPlayer)
    {
        world::IObject* vehicle = localPlayer->getVehicle();
        if (vehicle)
            localVehicleRoot = world::getRootParent(vehicle);
    }

    // : the visible set is rebuilt from scratch every frame - visible root objects that
    // carry mobile physics, i.e. exactly the things whose transform moves between ticks. The mask
    //  is one of the thirteen the engine's predicators use.
    m_objects.resize(0);
    world::ObjectFlagPredicator predicator(world::IObject::OFIsVisible |
                                           world::IObject::OFHasMobilePhysics |
                                           world::IObject::OFIsRootParent);

    if (interpFastOn())
        poseSnapshotRoots(localVehicleRoot, fraction);      // m_objects stays empty
    else
    {
        dx9rend::IRenderView* view = renderer->getRenderView();

        world::objectManager->getObjectsFromGrid(*view->getFrustumPtr(), m_objects, &predicator,
                                                 true, 0.0f, 0.0f);
    }

    s_interpCollect = ::dice::hfe::mt::value(::dice::hfe::mt::InterpJobs) != 0 && ::dice::hfe::mt::onGameThread()
                      && ::dice::hfe::mt::sharedPoolWorkers() > 0;

    // : everything the query returned except the local player's own vehicle.
    for (std::vector<world::IObject*>::iterator it = m_objects.begin(); it != m_objects.end(); ++it)
    {
        if (*it != localVehicleRoot)
            interpolateObject(*it, fraction);
    }
    if (s_interpCollect)
        interpFlush(fraction);      // before the vehicle arm, which reads what was just set

    if (!localVehicleRoot)
        return;

    // : a free camera is not a vehicle - interpolate the camera's own object and stop.
    if (localVehicleRoot->getTemplate()->getClassID() == world::CID_FreeCameraTemplate)
    {
        world::ICameraObject* camera = localPlayer->getCamera();
        interpolateObject(static_cast<world::IObject*>(camera->queryInterface(world::IID_IObject)),
                          fraction);
        return;
    }

    // : otherwise the camera hangs off the soldier that owns it. Note that retail asks for
    // the Falcon device and its activity before testing the parent, even though `!falconActive` is
    // the last of the three conditions - the haptic device drives the view itself when it is live.
    world::ICameraObject* camera = localPlayer->getCamera();
    world::IObject* cameraObject = static_cast<world::IObject*>(camera->queryInterface(world::IID_IObject));
    world::IObject* cameraParent = cameraObject->getParent();

    io::IInputDevice* falcon =
        static_cast<io::IInputDeviceManager*>(io::inputDeviceManager)->getInputDevice(io::IDFFalcon);
    const bool falconActive = falcon ? falcon->isActive() : false;

    if (cameraParent
        && cameraParent->getTemplate()->getClassID() == world::CID_SoldierTemplate
        && !falconActive)
    {
        world::ISoldier* soldier =
            static_cast<world::ISoldier*>(cameraParent->queryInterface(world::IID_ISoldier));

        // : the soldier's transform is snapshotted before the vehicle is interpolated and
        // written back afterwards, so interpolating the vehicle cannot drag the view with it.
        const bool relative = (cameraParent->getParent() != 0);
        Mat4 transform(relative ? cameraParent->getRelativeTransformation()
                                : cameraParent->getAbsoluteTransformation());

        interpolateObject(localVehicleRoot, fraction);

        if (relative)
        {
            cameraParent->setRelativeTransformation(transform);
        }
        else
        {
            // : only the translation is taken from where the soldier ended up; the
            // orientation stays as it was snapshotted. (The PE loads m[14] and m[13] onto the x87
            // stack, moves m[12] as an integer, then stores all three - order is immaterial here.)
            const Mat4& current = cameraParent->getAbsoluteTransformation();
            transform.m[12] = current.m[12];
            transform.m[13] = current.m[13];
            transform.m[14] = current.m[14];
            cameraParent->setAbsoluteTransformation(transform);
        }

        // : the mouse delta this frame, applied to the soldier's camera. Retail does NOT
        // test the mouse pointer before dispatching on it.
        io::IAdvancedInputDevice* mouse = static_cast<io::IAdvancedInputDevice*>(
            static_cast<io::IInputDeviceManager*>(io::inputDeviceManager)->getInputDevice(io::IDFMouse));

        float deltaX = 0.0f;
        float deltaY = 0.0f;
        if (gameLogic->isServer() || gameLogic->getGameStatus() != 4)
            mouse->peakXYAxis(deltaX, deltaY);

        // : and it is thrown away again whenever something on screen owns the pointer.
        if (bf2Engine->getMenuActive()
            || (bf2Engine->bf2Console && bf2Engine->bf2Console->getConsoleActive())
            || (hudManager && hudManager->hasActiveMenu()))
        {
            deltaX = 0.0f;
            deltaY = 0.0f;
        }

        soldier->increaseSoldierCameraTransformation(deltaX, deltaY);
        return;
    }

    // : no soldier to keep still - interpolate the vehicle root itself. Retail re-resolves
    // the root even though localVehicleRoot already is one; getRootParent answers from the cache.
    interpolateObject(world::getRootParent(localVehicleRoot), fraction);
}

#else
// ELF 0x0813C4F0 and 0x0813CF30 contain only prologue/return instructions.
void BF2FrameInterpolator::setExtrapolateFrame(bool) {}
void BF2FrameInterpolator::interpolateObjectStates(float, float) {}
#endif

// ELF 0x0813CF40 (restoreObjectStates). Restores each object's simulation transform, then empties the
// snapshot list with resize(0), retaining capacity.
void BF2FrameInterpolator::postRender()
{
    drawn_transforms::beginFrame();                     // [CHOSEN, not recovered] see DrawnTransforms.h
#if !DEDICATED
    restoreSnapshotRoots();                             // openbf2.mt.interpFast
#endif
    for (std::vector<Entry>::iterator it = m_entries.begin(); it != m_entries.end(); ++it)
    {
        // [CHOSEN, not recovered] openbf2.effects.bloodSync: keep the transform a root soldier
        // was just drawn with before the simulation transform is put back.
        if (!it->object->getParent()
            && it->object->getTemplate()->getClassID() == world::CID_SoldierTemplate)
            drawn_transforms::record(it->object, it->object->getAbsoluteTransformation());

        // The object pointer is dereferenced unguarded, exactly as retail does.
        if (it->object->getParent())
            it->object->setRelativeTransformation(it->transform);
        else
            it->object->setAbsoluteTransformation(it->transform);
    }
    m_entries.resize(0);
}

// ELF 0x0813C500 (storeObjectStates). Snapshots eligible visible objects before simulation.
// Requires initialized world/render services and a valid render view; missing view
// is fatal. Keep repeated vehicle lookups because they may clear expired references.
void BF2FrameInterpolator::update(int ticks)
{
    if (!m_enabled)
        return;

    m_ticks = ticks;
    m_objects.resize(0);

    world::IObject* localVehicleRoot = 0;
    world::IPlayer* localPlayer = world::playerManager->getLocalHumanPlayer();   // +0x30
    if (localPlayer && localPlayer->getVehicle())                       // +0x44, asked twice
        localVehicleRoot = world::getRootParent(localPlayer->getVehicle());

    world::ObjectFlagPredicator predicator(world::IObject::OFIsVisible |
                                           world::IObject::OFHasMobilePhysics |
                                           world::IObject::OFIsRootParent);

#if DEDICATED
    // [PLATFORM] The dedicated ELF has no renderer lookup. It reports the missing
    // view, then dereferences that null view if the diagnostic is filtered.
    dx9rend::IRenderView* view = 0;
#else
    dx9rend::IRenderer* renderer =
        static_cast<dx9rend::IRenderer*>(classManager->getSingleton("Renderer"));
    dx9rend::IRenderView* view = renderer->getRenderView();
#endif
    if (!view)
        Debug(DebugTypeError, kSourcePath, 83, "") << "no renderview";

    world::objectManager->getObjectsFromGrid(*view->getFrustumPtr(), m_objects, &predicator,
                                             true, 0.0f, 0.0f);         // +0x74, then +0x40

    for (std::vector<world::IObject*>::iterator it = m_objects.begin(); it != m_objects.end(); ++it)
    {
        if (*it != localVehicleRoot)
            snapshotObject(*it);
    }
#if !DEDICATED
    // openbf2.mt.interpFast: the objects that have a snapshot of this tick. The local vehicle is in the list too, for a
    // player who leaves it during the tick.
    s_snapshotRoots.clear();
    for (std::vector<world::IObject*>::iterator it = m_objects.begin(); it != m_objects.end(); ++it)
        s_snapshotRoots.push_back((*it)->getWeakPtr());
#endif

    if (localPlayer)
    {
        if (localPlayer->getVehicle()
            && localPlayer->getVehicle()->getTemplate()->getClassID() == world::CID_FreeCameraTemplate)
        {
            world::ICameraObject* camera = localPlayer->getCamera();    // +0x17C
            world::IObject* cameraObject =
                static_cast<world::IObject*>(camera->queryInterface(world::IID_IObject));
            if (!cameraObject)
                Debug(DebugTypeError, kSourcePath, 109, "") << "no comp for camera";
            snapshotObject(cameraObject);
        }
        else if (localPlayer->getVehicle())                             // asked again
        {
            snapshotObject(world::getRootParent(localPlayer->getVehicle()));
        }
    }
}

// ELF 0x0813D050 (storeObjectState). Snapshots sibling and child transforms, allocating storage on
// first use. Roots use absolute transforms; only parented rotational bundles use
// relative transforms. A terminal non-camera leaf without geometry ends the walk.
void BF2FrameInterpolator::snapshotObject(world::IObject* object)
{
    for (world::IObject* current = object; current != 0; current = current->getSibling())
    {
        if (!current->getChild() && !current->getSibling() && !current->m_geometry)   // +0xEC, +0x2C, +0x38
        {
            const unsigned int classId = current->getTemplate()->getClassID();
            if (classId != world::CID_CameraTemplate && classId != world::CID_FreeCameraTemplate)
                return;                                                 // the whole walk
        }

        if (current->getParent())                                       // +0x28
        {
            if (const_cast<world::IObjectTemplate*>(current->getTemplate())
                    ->queryImplementation(world::CID_RotationalBundleTemplate))
            {
                if (!current->m_interpolationTransformation)
                    current->m_interpolationTransformation = new Mat4(Mat4::getIdentity());
                *current->m_interpolationTransformation = current->getRelativeTransformation();   // +0xE4
            }
        }
        else
        {
            if (!current->m_interpolationTransformation)
                current->m_interpolationTransformation = new Mat4(Mat4::getIdentity());
            *current->m_interpolationTransformation = current->getAbsoluteTransformation();       // +0x80
        }

        snapshotObject(current->getChild());
    }
}

// ELF 0x0813C910 (interpolateObjectState). Temporarily interpolates objects between their snapshot and current
// transforms; postRender restores the originals. Skips vertical changes of 4 units
// or more. Parented soldiers and rotational bundles use relative transforms.
void BF2FrameInterpolator::interpolateObject(world::IObject* object, float fraction)
{
    for (world::IObject* current = object; current != 0; current = current->getSibling())
    {
        const unsigned int classId = current->getTemplate()->getClassID();   // unconditional here
        if (!current->getChild() && !current->getSibling() && !current->m_geometry
            && classId != world::CID_CameraTemplate && classId != world::CID_FreeCameraTemplate)
            return;                                                     // the whole walk

        const Mat4* currentTransform;
        bool eligible = true;
        if (current->getParent())
        {
            currentTransform = &current->getRelativeTransformation();   // +0xE4, fetched first
            eligible = classId == world::CID_SoldierTemplate
                    || const_cast<world::IObjectTemplate*>(current->getTemplate())
                           ->queryImplementation(world::CID_RotationalBundleTemplate) != 0;
        }
        else
        {
            currentTransform = &current->getAbsoluteTransformation();   // +0x80
        }

        if (eligible)
        {
            const Mat4* previous = current->m_interpolationTransformation;   // +0x08
            // The 4 m limit (ds:0x89D7C4) is a teleport guard on the vertical axis only.
            // [CHOSEN, not recovered] Projectiles and tracers get 100 m: at 4 m per tick, steep fire is
            // drawn at the tick rate. docs/retail-fixes.md, "Steep fire is interpolated".
            const float rise = previous ? std::fabs(currentTransform->m[13] - previous->m[13]) : 0.0f;
            if (previous && (rise < 4.0f
                             || (rise < 100.0f && !current->getParent()
                                 && current->queryInterface(world::IID_IProjectileObject))))
            {
                Entry entry;                                            //  twice, then 0x45BF30
                entry.object = current;
                entry.transform = *currentTransform;
                m_entries.push_back(entry);

                if (s_interpCollect)
                {
                    InterpTask task;
                    task.object = current;
                    task.previous = previous;
                    task.current = *currentTransform;
                    s_interpTasks.push_back(task);
                }
                else
                {
                    Mat4 out;
                    interpBlend(*previous, *currentTransform, fraction, out);
                    interpApply(current, out);
                }
            }
        }

        interpolateObject(current->getChild(), fraction);
    }
}

} // namespace hfe
} // namespace dice
