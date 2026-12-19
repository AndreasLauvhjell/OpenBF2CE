// [CHOSEN, not recovered] openbf2.mt.interpFast (client): the pose setter of the frame interpolation.
#ifndef SCENE_OBJECT_INTERPOLATEDPOSE_H
#define SCENE_OBJECT_INTERPOLATEDPOSE_H

#if !DEDICATED

namespace dice {
namespace hfe {

struct Mat4;

namespace world {

class IObject;

/// Writes a pose that lasts until the end of the frame, or puts the simulation pose back: the absolute transform of a
/// parentless object, the relative one of a parented object. It does what setAbsoluteTransformation and
/// setRelativeTransformation do, except that the object is not queued for the grid: the grid is updated after the
/// simulation pose is back, so it has nothing to do there.
/// Touches only the object and what hangs on it, so several threads may each handle an object tree of their own.
/// Returns false and changes nothing when the ordinary setter is needed (light sources, and a parented object that has
/// moved against its parent, which also makes the bounds of the parents dirty). Call that one on the game thread.
bool setInterpolatedPose(IObject* object, const Mat4& transform);

} // namespace world
} // namespace hfe
} // namespace dice

#endif // !DEDICATED
#endif // SCENE_OBJECT_INTERPOLATEDPOSE_H
