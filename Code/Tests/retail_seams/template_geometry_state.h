// [TEMP] [CHOSEN, not recovered] Caller-owned templates and streams for replay.
#pragma once
#include "../../BF2/Game/Objects/TemplateLeaves.h"
namespace retail_seam {
void addAreaLinePoint(dice::hfe::world::AreaObjectTemplate&,const dice::hfe::Vec2&);
const dice::hfe::LocalBoundingBox& areaBounds(const dice::hfe::world::AreaObjectTemplate&);
void setTreeDiameter(dice::hfe::world::SimpleObjectTemplate&,float);
bool writeSimpleTemplate(dice::hfe::world::SimpleObjectTemplate&,dice::hfe::io::IStream&);
void setSimpleTemplateVectors(dice::hfe::world::SimpleObjectTemplate&,const dice::hfe::Vec3& inertia,
    const dice::hfe::Vec3& collisionOffset,const dice::hfe::Vec3& positionOffset);
}
