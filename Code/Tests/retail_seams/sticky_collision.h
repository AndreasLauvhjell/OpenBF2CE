// [TEMP] [CHOSEN, not recovered] ELF state access; callbacks remain typed production interfaces.
#pragma once
#include "../../BF2/Game/Objects/Projectiles/CollisionComponents/StickyCollisionComp.h"
#include "../../BF2/Game/Objects/Projectiles/ProjectileCompTemplates.h"
namespace retail_seam {
void setStickyPending(dice::hfe::world::StickyCollisionComp&, bool);
bool stickyPending(const dice::hfe::world::StickyCollisionComp&);
void setStickyCosine(dice::hfe::world::StickyCollisionCompTemplate&, float);
#if DEDICATED && !defined(_MSC_VER)
void rebuildStickyFrame(dice::hfe::Mat4&, const dice::hfe::Vec3&);
void translateStickyFrame(dice::hfe::Mat4&, float along, const dice::hfe::Vec3&);
#endif
}
