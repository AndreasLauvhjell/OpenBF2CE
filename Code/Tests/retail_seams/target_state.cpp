// [TEMP] [CHOSEN, not recovered] Uses the real object's weak control block.
#include "component_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(TargetPoint, TargetComp, Vec3, m_targetPoint)
RETAIL_MEMBER(TargetObject, TargetComp, WeakPtr<IObject>, m_targetObject)
RETAIL_MEMBER(TargetLock, TargetComp, bool, m_targetLock)
} }
namespace retail_seam {
using namespace access;
void setTargetState(TargetComp& o, const Vec3& point, IObject* target, bool locked) {
    o.*member(TargetPoint{})=point;
    o.*member(TargetObject{})=target ? target->getWeakPtr() : WeakPtr<IObject>();
    o.*member(TargetLock{})=locked;
}
}
