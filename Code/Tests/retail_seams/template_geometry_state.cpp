// [TEMP] [CHOSEN, not recovered] Template entry points and public geometric state.
#include "../../BF2/Game/Objects/TemplateLeaves.h"
#include "template_geometry_state.h"
namespace retail_seam {
void addAreaLinePoint(dice::hfe::world::AreaObjectTemplate& t,const dice::hfe::Vec2& point)
{ t.addLinePoint(point); }
const dice::hfe::LocalBoundingBox& areaBounds(const dice::hfe::world::AreaObjectTemplate& t)
{ return t.m_areaBounds; }
void setTreeDiameter(dice::hfe::world::SimpleObjectTemplate& t,float diameter)
{ t.setTreeCollisionDiameter(diameter); }
}
