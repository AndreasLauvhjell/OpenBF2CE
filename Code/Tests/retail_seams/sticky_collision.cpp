// [TEMP] [CHOSEN, not recovered] Arithmetic and attachment state from the production TU.
#include "../../BF2/Game/Objects/Projectiles/CollisionComponents/StickyCollisionComp.cpp"
#include "sticky_collision.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(StickyPending, StickyCollisionComp, bool, m_pendingStick)
RETAIL_MEMBER(StickyTransform, StickyCollisionComp, Mat4, m_stickTransform)
RETAIL_MEMBER(StickyCosine, StickyCollisionCompTemplate, float, m_maxStickAngle)
} }
namespace retail_seam {
using namespace access;
void setStickyPending(StickyCollisionComp& component, bool pending)
{ component.*member(StickyPending{}) = pending; }
bool stickyPending(const StickyCollisionComp& component)
{ return component.*member(StickyPending{}); }
void setStickyCosine(StickyCollisionCompTemplate& objectTemplate, float cosine)
{ objectTemplate.*member(StickyCosine{}) = cosine; }
#if DEDICATED && !defined(_MSC_VER)
void rebuildStickyFrame(Mat4& frame, const Vec3& normal)
{ dice::hfe::world::stickyFrame(frame,normal); }
void translateStickyFrame(Mat4& frame, float along, const Vec3& normal)
{ dice::hfe::world::stickyTranslation(frame,along,normal); }
#endif
}
