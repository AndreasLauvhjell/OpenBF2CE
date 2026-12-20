// [TEMP] [CHOSEN, not recovered] Access only; replay calls the production body.
#include "object_network_state.h"
namespace retail_seam {
dice::hfe::RotationalBundleNetworkable::Record* rotationNetworkUpdates(dice::hfe::RotationalBundleNetworkable& n)
{ return n.m_records; }
unsigned& rotationNetworkMask(dice::hfe::RotationalBundleNetworkable& n)
{ return n.m_localStateMask; }
}
