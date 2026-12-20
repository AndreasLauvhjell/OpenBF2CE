// [TEMP] [CHOSEN, not recovered] Real-body access checks; no game startup or sockets.
#include "soldier_state.h"
#include "fixture_blocks.h"
#include "physics_node_fixture.h"
#include "soldier_tick_state.h"
#include "effect_bundle_fixture.h"
#include "callback_boundaries.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Game/Objects/PlayerControlObjectTemplate.h"
#include "../../BF2/Game/Objects/RotationalBundleTemplate.h"
#include <cmath>
#include <cstdio>
using namespace retail_seam;
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
int checks,failures;
void check(bool value,const char* name) { ++checks; if (!value) { std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
struct RechargeControl : PlayerControlObject {
    explicit RechargeControl(const PlayerControlObjectTemplate* t) : PlayerControlObject(t) {}
    ~RechargeControl() { Object::destroy(false); }
    float getSprintFactor() override { return 2.0f; }
};
struct ControlUpdateLogicBoundary : CoolingLogicBoundary {
    bool isServer() const override { return false; }
};
}
int fixture()
{
    PhysicsNodeFixture physicsEnvironment;
    SoldierPhysicsNode node;
    node.setEnabled(true);
    soldierFriction(node)=Vec3{2,4,6}; soldierContactCount(node)=2;
    node.addFrictionAtAbsolutePosition(Vec3{0,0,0},Vec3{5,8,11});
    // ELF 08375A19..08375A93: (old*2 + value)/3, incrementing +AC.
    check(soldierFriction(node).x==3 && soldierFriction(node).y==16.0f/3.0f
        && soldierFriction(node).z==23.0f/3.0f && soldierContactCount(node)==3,"node friction mean");
    node.initLatencyCompensation();
    check(soldierLatency(node)!=nullptr,"owned latency ring available");
    soldierLatencyIndex(node)=7;
    soldierLatency(node)[6].pose=2;
    check(soldierLatencyIndex(node)==7 && soldierLatency(node)[6].pose==2,"latency raw state");
    SoldierResponsePhysics response;
    response.setEnabled(true);
    SoldierContactState state{}; state.grip=1; state.friction=1;
    setSoldierContactState(response,state);
    // ELF 0837AF24..0837AFF4: no material lookup when ownMaterial=0.
    response.internalImpulseOn(Vec3{1,2,3},Vec3{0,2,0},-0.25f,0,0,false);
    state=soldierContactState(response);
    check(state.count==1 && state.flags==1 && state.positionAdjust.y==0.5f
        && state.speedAdjust.y==-2 && state.averageSpeed.x==1,"real contact impulse");
    const auto previous=exchangeSoldierContactTuning({1.25f,1.5f,0.75f});
    const auto replacement=exchangeSoldierContactTuning(previous);
    check(replacement.pivot==1.25f && replacement.crouch==1.5f && replacement.prone==0.75f,"contact tuning restoration");
    const float minimum=exchangeSoldierSpringMinimum(0.001f);
    float displacement=0.5f; soldierSpring(1,displacement,0.1f);
    check(displacement==0.475f,"081B3CD0 real spring");
    exchangeSoldierSpringMinimum(minimum);
    SprintState sprint;
    sprint.m_constant0=1; sprint.m_constant1=2; sprint.m_stamina=0.5f;
    sprint.m_sprintRequested=false; sprint.m_isSprinting=false;
    // ELF 0808B555..0808B572: NaN recharge factor skips the update.
    sprint.handleUpdate(false,std::nanf(""),0.2f);
    check(sprint.m_stamina==0.5f,"sprint unordered recharge refusal");
    // Reuse the real object-manager/culler environment of network_state_fixture.cpp.
    EffectBundleTemplate anchorTemplate;
    EffectBundleFixture anchor(&anchorTemplate);
    PlayerControlObjectTemplate controlTemplate;
    ControlUpdateLogicBoundary logic;
    auto* previousLogic=gameLogic;
    gameLogic=&logic;
    {
        RechargeControl control(&controlTemplate);
        auto& state=controlSprintState(control);
        state.m_constant0=1; state.m_constant1=2; state.m_stamina=0.5f;
        state.m_sprintRequested=false; state.m_isSprinting=false;
        // ELF 0819CE4B passes zero; 0808B555..0808B572 adds dt/recoveryTime.
        control.handleUpdate(0.25f,0);
        check(control.getSprintStamina()==0.625f && !control.getIsSprinting(),
              "idle control with positive sprint factor recharges");
    }
    gameLogic=previousLogic;
    std::printf("soldier fixture: %d failures\n",failures);
    return failures?1:0;
}
int main(int argc,char** argv)
{
#if !defined(_WIN32)
    return runFixtureBlocks(argc,argv,"soldier fixture",{{"replay",[]{fixture();}}},checks,failures);
#else
    return fixture();
#endif
}
