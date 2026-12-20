// [TEMP] [CHOSEN, not recovered] Compile the real node with replay access.
#include "../../BF2/Physics/SoldierPhysicsNode.cpp"
#include "soldier_state.h"
#include "member_access.h"
using namespace dice::hfe::world;
namespace retail_seam { namespace access {
RETAIL_MEMBER(SoldierNodeLatency,SoldierPhysicsNode,SoldierPhysicsNode::LatencyEntry*,m_latency)
RETAIL_MEMBER(SoldierNodeIndex,SoldierPhysicsNode,int,m_latencyIndex)
RETAIL_MEMBER(SoldierNodeAngular,SoldierPhysicsNode,Vec3,m_rotationalSpeed)
RETAIL_MEMBER(SoldierNodeFriction,SoldierPhysicsNode,Vec3,m_positionalFriction)
RETAIL_MEMBER(SoldierNodeCount,SoldierPhysicsNode,int,m_frictionCount)
} }
namespace retail_seam {
using namespace access;
SoldierPhysicsNode::LatencyEntry* soldierLatency(SoldierPhysicsNode& n) { return n.*member(SoldierNodeLatency{}); }
int& soldierLatencyIndex(SoldierPhysicsNode& n) { return n.*member(SoldierNodeIndex{}); }
Vec3& soldierAngularSpeed(SoldierPhysicsNode& n) { return n.*member(SoldierNodeAngular{}); }
Vec3& soldierFriction(SoldierPhysicsNode& n) { return n.*member(SoldierNodeFriction{}); }
int& soldierContactCount(SoldierPhysicsNode& n) { return n.*member(SoldierNodeCount{}); }
}
