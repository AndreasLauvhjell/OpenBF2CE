// [TEMP] [CHOSEN, not recovered] Access only; replay calls the production body.
#include "object_network_state.h"
namespace retail_seam {
dice::hfe::SimpleObjectNetworkable::UPDATE* simpleObjectNetworkUpdates(dice::hfe::SimpleObjectNetworkable& n)
{ return n.m_records; }
}
