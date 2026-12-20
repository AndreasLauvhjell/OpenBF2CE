// [TEMP] [CHOSEN, not recovered] Access only; replay calls the production body.
#include "object_network_state.h"
namespace retail_seam {
dice::hfe::EngineNetworkable::Record* engineNetworkUpdates(dice::hfe::EngineNetworkable& n)
{ return n.m_records; }
}
