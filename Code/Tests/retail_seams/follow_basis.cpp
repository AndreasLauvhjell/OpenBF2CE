// [TEMP] [CHOSEN, not recovered] Drive the real follow frame arithmetic without object callbacks.
#include "../../BF2/Game/Objects/Projectiles/FollowComponents/DefaultFollowComp.cpp"
#include "component_state.h"

namespace retail_seam {
void followHorizontalBasis(dice::hfe::Mat4& frame)
{
    dice::hfe::world::makeHorizontalBasis(frame);
}
#if DEDICATED && !defined(_MSC_VER)
FollowIntermediates followIntermediates(const dice::hfe::Vec3& origin,
    const dice::hfe::Vec3& first, const dice::hfe::Vec3& second,
    const dice::hfe::Vec3& projectileVelocity, const dice::hfe::Vec3& targetVelocity,
    float factor, bool targetNodePresent)
{
    using namespace dice::hfe::world;
    using namespace bf2x87;
    const dice::hfe::Vec3 initial=followStore({sub(wide(first.x),wide(origin.x)),
        sub(wide(first.y),wide(origin.y)),sub(wide(first.z),wide(origin.z))});
    // ELF 0x08295FD3 skips prediction and reaches 0x0829610F with the initial direction.
    if (!targetNodePresent)
        return {initial,first,initial,0.0f,store(followLength(initial))};
    const float arrival=followArrivalTime(initial,projectileVelocity);
    const auto prediction=followPrediction(origin,second,targetVelocity,arrival,factor);
    return {initial,prediction.position,prediction.direction,arrival,
            store(followLength(prediction.direction))};
}
#endif
}
