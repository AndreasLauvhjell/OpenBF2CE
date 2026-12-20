// [TEMP] [CHOSEN, not recovered] Access only; all dispatch stays in production.
#include "soldier_network_state.h"
#include "member_access.h"
using dice::hfe::io::NetworkableBase;
namespace retail_seam { namespace access {
RETAIL_MEMBER(RingForce,NetworkableBase,bool,m_forceFullUpdate)
RETAIL_MEMBER(RingCount,NetworkableBase,int,m_count)
RETAIL_MEMBER(RingHead,NetworkableBase,int,m_head)
RETAIL_MEMBER(RingTail,NetworkableBase,int,m_tail)
RETAIL_MEMBER(RingPrevious,NetworkableBase,int,m_prev)
RETAIL_MEMBER(RingNext,NetworkableBase,int,m_next)
RETAIL_MEMBER(RingStart,NetworkableBase,unsigned,m_updateStartBitPos)
} }
namespace retail_seam {
using namespace access;
NetworkRingState networkRingState(const NetworkableBase& n)
{ return {n.*member(RingForce{}),n.*member(RingCount{}),n.*member(RingHead{}),n.*member(RingTail{}),n.*member(RingPrevious{}),n.*member(RingNext{}),n.*member(RingStart{})}; }
void setNetworkRingState(NetworkableBase& n,const NetworkRingState& s)
{
    n.*member(RingForce{})=s.forceFull; n.*member(RingCount{})=s.count;
    n.*member(RingHead{})=s.head; n.*member(RingTail{})=s.tail;
    n.*member(RingPrevious{})=s.previous; n.*member(RingNext{})=s.next;
    n.*member(RingStart{})=s.startBit;
}
dice::hfe::SoldierNetworkable::UPDATE* soldierNetworkUpdates(dice::hfe::SoldierNetworkable& n)
{ return n.m_updates; }
}
