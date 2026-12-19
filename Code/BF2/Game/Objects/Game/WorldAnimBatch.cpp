// [CHOSEN, not recovered] openbf2.mt.worldAnimJobs, see WorldAnimBatch.h.

#include "WorldAnimBatch.h"

#include "../../../Animation/BoneAnimation/AnimationSystem.h"

#if !DEDICATED
#  ifndef NOMINMAX
#      define NOMINMAX                  // JobPool.h includes windows.h
#  endif
#  include "../../../Core/Mt/JobPool.h"
#  include "../../../Animation/BoneAnimation/BundlePlayer.h"
#  include "../IObject.h"
#  include "../IObjectComponent.h"      // TemplateMessage
#  include <vector>
#endif

namespace dice {
namespace hfe {
namespace world {
namespace worldanim {

void run(const Step& step)
{
    if (step.itemSystem)
    {
        step.active->copyStateToSystem(step.itemSystem, true);                  // +0x28
        if (step.syncItemMovement)
            step.itemSystem->syncMovementAnimations(step.active);               // +0x44
        else
            step.itemSystem->setTriggerMovement(step.movementDt, Vec3::getZero(), 0.0f, Vec3::getZero());
        step.itemSystem->update(step.item, step.dt);                            // +0x10
    }
    if (step.vehicleSystem)
    {
        step.active->copyStateToSystem(step.vehicleSystem, false);
        step.vehicleSystem->update(step.vehicle, step.dt);
    }
    if (step.hasWeapon)
    {
        if (step.weaponZoom)
            step.active->setTriggerMessage(4);                                  // +0x30
        else
            step.active->clearTriggerMessage(4);                                // +0x38
        if (step.weaponFiring)
            step.active->setTriggerMessage(1);
        else
            step.active->clearTriggerMessage(1);
    }
    step.active->update(step.object, step.dt);                                  // +0x10
}

#if DEDICATED

void begin() {}
void end() {}
bool collecting() { return false; }
void add(const Step&) {}

#else

namespace {

// Game thread only; the workers read s_steps and fill s_messages while it waits for them.
bool              s_collecting = false;
std::vector<Step> s_steps;
std::vector<std::vector<anim::BundlePlayer::Message> > s_messages;      // per step; kept between frames

anim::AnimationSystem* own(anim::IAnimationSystem* system)
{
    return static_cast<anim::AnimationSystem*>(system);                         // the only implementation
}

void mark(const Step& step, bool pending)
{
    own(step.active)->setUpdatePending(pending);
    if (step.itemSystem)
        own(step.itemSystem)->setUpdatePending(pending);
    if (step.vehicleSystem)
        own(step.vehicleSystem)->setUpdatePending(pending);
}

void stepRange(void*, unsigned int begin, unsigned int end)
{
    for (unsigned int i = begin; i < end; ++i)
    {
        anim::BundlePlayer::captureMessages(&s_messages[i]);
        run(s_steps[i]);
        anim::BundlePlayer::captureMessages(0);
    }
}

void flush()
{
    const unsigned int count = static_cast<unsigned int>(s_steps.size());
    if (count == 0)
        return;
    for (unsigned int i = 0; i < count; ++i)
        mark(s_steps[i], false);
    if (s_messages.size() < count)
        s_messages.resize(count);
    ::dice::hfe::mt::JobPool::instance().parallelFor(count, 1, stepRange, 0, "job: soldier animation");
    s_steps.clear();

    for (unsigned int i = 0; i < count; ++i)
    {
        // A receiver may add steps (no known one does) but never fills s_messages outside flush().
        for (std::size_t m = 0; m < s_messages[i].size(); ++m)
            s_messages[i][m].object->handleMessage(static_cast<TemplateMessage>(s_messages[i][m].message), 0, false);
        s_messages[i].clear();
    }
}

} // namespace

void begin()
{
    anim::AnimationSystem::s_settle = &flush;
    s_collecting = ::dice::hfe::mt::value(::dice::hfe::mt::WorldAnimJobs) != 0
                && ::dice::hfe::mt::JobPool::instance().workers() > 0;
}

void end()
{
    s_collecting = false;
    flush();
}

bool collecting() { return s_collecting; }

void add(const Step& step)
{
    if (own(step.active)->updatePending()
        || (step.itemSystem && own(step.itemSystem)->updatePending())
        || (step.vehicleSystem && own(step.vehicleSystem)->updatePending()))
        flush();
    s_steps.push_back(step);
    mark(step, true);
}

#endif // DEDICATED

} // namespace worldanim
} // namespace world
} // namespace hfe
} // namespace dice
