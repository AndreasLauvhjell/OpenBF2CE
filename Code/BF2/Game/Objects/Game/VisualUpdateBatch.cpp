// [CHOSEN, not recovered] openbf2.mt.animJobs, see VisualUpdateBatch.h.

#include "VisualUpdateBatch.h"

#if !DEDICATED

#ifndef NOMINMAX
#    define NOMINMAX                    // JobPool.h includes windows.h
#endif
#include "../../../Core/Mt/JobPool.h"

#include "../../../Animation/BoneAnimation/BoneAnimation.h"
#include "../../../Animation/BoneAnimation/Skeleton.h"
#include "../../../Math/Mat4.h"
#include "../IObject.h"

#include <cmath>

namespace dice {
namespace hfe {
namespace world {
namespace visualbatch {

namespace {

struct Solve
{
    anim::Skeleton* skeleton;
    Mat4            parent;
    bool            hasParent;
    bool            usedOnly;           // transformUsedBones with s_usedBones[usedFirst, usedFirst + usedCount)
    unsigned int    usedFirst;
    unsigned int    usedCount;
};

struct Late
{
    IObject* object;
    void   (*finish)(IObject*);         // 0: the whole visual update of an object below a waiting one
};

// Game thread only; the workers read s_solves and s_usedBones while it waits for them.
bool                s_collecting = false;
std::vector<Solve>  s_solves;
std::vector<int>    s_usedBones;
std::vector<Late>   s_late;
std::vector<const IObject*> s_waiting;  // objects with a finish in s_late

void solveRange(void*, unsigned int begin, unsigned int end)
{
    for (unsigned int i = begin; i < end; ++i)
    {
        const Solve& solve = s_solves[i];
        const Mat4* const parent = solve.hasParent ? &solve.parent : 0;
        anim::Skeleton::beginJobSolve();
        if (solve.usedOnly)
            solve.skeleton->transformUsedBones(parent, solve.usedCount ? &s_usedBones[solve.usedFirst] : 0,
                                               solve.usedCount);
        else
            solve.skeleton->transform(parent, -1);
        anim::Skeleton::endJobSolve();
    }
}

bool belowWaiting(const IObject* object)
{
    if (s_waiting.empty())
        return false;
    for (const IObject* node = object->getParent(); node; node = node->getParent())
        for (std::size_t i = 0; i < s_waiting.size(); ++i)
            if (s_waiting[i] == node)
                return true;
    return false;
}

// The body of the loop in PE 0x100F7E80 (Geom/ObjectDrawer.cpp objectDrawerVisualDistanceUpdate), same arithmetic.
void updateOne(IObject* object, float time, const Mat4* view)
{
    const Mat4& objectMatrix = object->getVisualAbsoluteTransformation();
    const float dx = view->m[12] - objectMatrix.m[12];
    const float dy = view->m[13] - objectMatrix.m[13];
    const float dz = view->m[14] - objectMatrix.m[14];
    const float distance = static_cast<float>(::sqrt(static_cast<double>(dz * dz + dy * dy + dx * dx)));
    object->handleVisualUpdate(time, distance);
}

void update(IObject* const* objects, unsigned int count, float time, const Mat4* view)
{
    s_solves.clear();
    s_usedBones.clear();
    s_late.clear();
    s_waiting.clear();
    s_collecting = true;
    for (unsigned int i = 0; i < count; ++i)
    {
        IObject* const object = objects[i];
        if ((object->getFlags() & 0x00001000u) == 0)
            continue;
        if (belowWaiting(object))
        {
            const Late late = { object, 0 };
            s_late.push_back(late);
            continue;
        }
        updateOne(object, time, view);
    }
    s_collecting = false;

    if (!s_solves.empty())
        ::dice::hfe::mt::JobPool::instance().parallelFor(static_cast<unsigned int>(s_solves.size()), 1, solveRange, 0, "job: soldier skeletons");

    for (std::size_t i = 0; i < s_late.size(); ++i)
    {
        if (s_late[i].finish)
            s_late[i].finish(s_late[i].object);
        else
            updateOne(s_late[i].object, time, view);
    }
}

// RendDX9.dll calls update() through the shared table.
const bool s_registered = (::dice::hfe::mt::table().visualUpdate = reinterpret_cast<void*>(static_cast<UpdateFn>(&update)), true);

} // namespace

bool deferSolve(anim::Skeleton* skeleton, const Mat4* parent, const std::vector<int>* usedBones)
{
    (void)s_registered;
    if (!s_collecting)
        return false;
    // The root bone's random shake draws from the game thread's rand(): such a skeleton is solved at once, in order.
    for (std::size_t i = 0; i < skeleton->m_pendingStages.size(); ++i)
    {
        const anim::Skeleton::ApplyStage& stage = skeleton->m_pendingStages[i];
        if (stage.m_animA->m_jitterChance != 0 || (stage.m_animB && stage.m_animB->m_jitterChance != 0))
            return false;
    }
    Solve solve;
    solve.skeleton = skeleton;
    solve.hasParent = parent != 0;
    solve.parent = parent ? *parent : Mat4::getIdentity();
    solve.usedOnly = usedBones != 0;
    solve.usedFirst = static_cast<unsigned int>(s_usedBones.size());
    solve.usedCount = usedBones ? static_cast<unsigned int>(usedBones->size()) : 0u;
    if (usedBones)
        s_usedBones.insert(s_usedBones.end(), usedBones->begin(), usedBones->end());
    s_solves.push_back(solve);
    return true;
}

void deferFinish(IObject* object, void (*finish)(IObject*))
{
    const Late late = { object, finish };
    s_late.push_back(late);
    s_waiting.push_back(object);
}

bool offGameThread()
{
    return ::dice::hfe::mt::table().gameThread != 0 && !::dice::hfe::mt::onGameThread();
}

} // namespace visualbatch
} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
