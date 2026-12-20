// [TEMP] [CHOSEN, not recovered] Actual serializer, using caller-owned templates and streams.
#include "../../BF2/Game/Objects/Base/SimpleObjectTemplate.h"
#include "template_geometry_state.h"
#include "member_access.h"
namespace retail_seam { namespace access {
using dice::hfe::world::SimpleObjectTemplate;
using dice::hfe::Vec3;
RETAIL_MEMBER(ScriptInertia,SimpleObjectTemplate,Vec3,m_inertiaModifier)
RETAIL_MEMBER(ScriptCollisionOffset,SimpleObjectTemplate,Vec3,m_centerOfCollisionOffset)
RETAIL_MEMBER(ScriptPositionOffset,SimpleObjectTemplate,Vec3,m_relativePositionOffset)
} }
namespace retail_seam {
bool writeSimpleTemplate(dice::hfe::world::SimpleObjectTemplate& t,dice::hfe::io::IStream& stream)
{ return t.makeScript(&stream); }
void setSimpleTemplateVectors(dice::hfe::world::SimpleObjectTemplate& t,const dice::hfe::Vec3& inertia,
    const dice::hfe::Vec3& collisionOffset,const dice::hfe::Vec3& positionOffset)
{
    t.*member(access::ScriptInertia{})=inertia;
    t.*member(access::ScriptCollisionOffset{})=collisionOffset;
    t.*member(access::ScriptPositionOffset{})=positionOffset;
}
}
