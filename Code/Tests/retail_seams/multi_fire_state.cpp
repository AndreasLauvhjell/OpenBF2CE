// [TEMP] [CHOSEN, not recovered] Real constructor and origin methods, with borrowed inputs.
#include "component_state.h"
#include "member_access.h"
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(Barrels, MultiFireComp, std::vector<IObject*>, m_barrels)
struct BarrelOrigin {
    using Type = void (MultiFireComp::*)(int,Mat4&) const;
    friend Type member(BarrelOrigin);
};
template struct Expose<BarrelOrigin,&MultiFireComp::getProjectileOriginForBarrel>;
} }
namespace retail_seam {
using namespace access;
MultiFireComp* makeMultiFire(MultiFireCompTemplate* objectTemplate, IObject* owner) {
    auto* object = new MultiFireComp(objectTemplate);
    object->setObject(owner);
    object->WeaponComp::init(owner);
    return object;
}
void destroyMultiFire(MultiFireComp* object) { delete object; }
void setMultiBarrels(MultiFireComp& object, const std::vector<IObject*>& barrels) {
    object.*member(Barrels{})=barrels;
}
void multiBarrelOrigin(const MultiFireComp& object, int index, Mat4& output) {
    (object.*member(BarrelOrigin{}))(index,output);
}
}
