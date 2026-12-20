// [TEMP] [CHOSEN, not recovered] Access only; production dispatch is never replaced.
#include "history_network_state.h"
#include "member_access.h"
#include "../../BF2/Game/Utility/Vars.h"
#include <cstring>
namespace retail_seam { namespace access {
using dice::hfe::world::OverheadCamera;
using Pan=float[3];
RETAIL_MEMBER(OverheadScale,OverheadCamera,float,m_speedScale)
RETAIL_MEMBER(OverheadPan,OverheadCamera,Pan,m_panState)
RETAIL_MEMBER(OverheadTeam,OverheadCamera,int,m_defaultTeam)
using ControlHistory=dice::hfe::ControlPointNetworkable::BaseLine*;
RETAIL_MEMBER(ControlHistoryRing,dice::hfe::ControlPointNetworkable,ControlHistory,m_baselines)
} }
namespace retail_seam {
using namespace access;
int destroyableHealth(const dice::hfe::DestroyableObjectNetworkable& n,unsigned slot)
{ int value; std::memcpy(&value,&n.m_baselines[slot].hitPoints,4); return value; }
void setDestroyableHealth(dice::hfe::DestroyableObjectNetworkable& n,unsigned slot,int value)
{ std::memcpy(&n.m_baselines[slot].hitPoints,&value,4); }
void setOverheadMotion(OverheadCamera& camera,float scale,const dice::hfe::Vec3& pan,int team)
{
    camera.*member(OverheadScale{})=scale;
    auto& values=camera.*member(OverheadPan{}); values[0]=pan.x; values[1]=pan.y; values[2]=pan.z;
    camera.*member(OverheadTeam{})=team;
}
dice::hfe::Vec3 overheadMotion(const OverheadCamera& camera)
{ const auto& v=camera.*member(OverheadPan{}); return {v[0],v[1],v[2]}; }
float exchangeOverheadPositionLimit(float value)
{ float* p=dice::hfe::Vars::getFloat("overheadCamera-maxPositionDelta",7); float old=*p; *p=value; return old; }
dice::hfe::ControlPointNetworkable::BaseLine* controlPointHistory(dice::hfe::ControlPointNetworkable& n)
{ return n.*member(ControlHistoryRing{}); }
}
