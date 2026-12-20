// [TEMP] [CHOSEN, not recovered] Compile the production TU once for private tuning access.
#include "object_network_state.h"
#include "../../BF2/Game/Objects/Networkables/GenericProjectileNetworkable.cpp"
namespace retail_seam {
dice::hfe::GenericProjectileNetworkable::Record* projectileNetworkUpdates(dice::hfe::GenericProjectileNetworkable& n)
{ return n.m_records; }
ProjectileNetworkTuning exchangeProjectileNetworkTuning(const ProjectileNetworkTuning& next)
{
    using namespace dice::hfe;
    const ProjectileNetworkTuning previous={*g_localPredictionLerpTime,*g_localPredictionMinDelay};
    *g_localPredictionLerpTime=next.lerpTime;
    *g_localPredictionMinDelay=next.minimumDelay;
    return previous;
}
}
