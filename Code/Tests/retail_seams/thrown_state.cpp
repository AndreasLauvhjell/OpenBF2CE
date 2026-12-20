// [TEMP] [CHOSEN, not recovered] Invoke the production launch, including its base call.
#include "component_state.h"
#include "member_access.h"
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(ThrowStrength, ThrownFireComp, float, m_fireStrength)
RETAIL_MEMBER(ThrowSeed, IObject, unsigned int, m_objectId)
struct ThrowLaunch {
    using Type=bool (ThrownFireComp::*)();
    friend Type member(ThrowLaunch);
};
template struct Expose<ThrowLaunch,&ThrownFireComp::launchProjectile>;
} }
namespace retail_seam {
void setThrownStrength(ThrownFireComp& object,float strength)
{ object.*member(access::ThrowStrength{})=strength; }
void setThrownProjectileSeed(IObject& object,unsigned int seed)
{ object.*member(access::ThrowSeed{})=seed; }
bool launchThrown(ThrownFireComp& object)
{ return (object.*member(access::ThrowLaunch{}))(); }
}
