// [TEMP] [CHOSEN, not recovered] Access to the real spring baseline ring.
#include "network_motion_state.h"
namespace retail_seam {
dice::hfe::SpringNetworkable::BaseLine* springBaselines(dice::hfe::SpringNetworkable& n)
{ return n.m_baselines; }
}
