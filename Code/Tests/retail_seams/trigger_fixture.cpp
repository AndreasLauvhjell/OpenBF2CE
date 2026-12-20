// [TEMP] [CHOSEN, not recovered] Independent linked trigger blocks with the object-tick culler setup.
#if !defined(_WIN32)
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "exit_game_query.h"
#include "callback_boundaries.h"
#include "../../BF2/Game/Objects/Game/Trigger.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include "../../BF2/Core/System.h"
#include <cmath>
#include <cstdio>
#include "fixture_blocks.h"
#include <sys/wait.h>
#include <unistd.h>
using namespace retail_seam;
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace dice { namespace hfe { namespace world {
extern ResponsePhysicsManager* responsePhysicsManager;
} } }
namespace {
unsigned checks,failures;
void check(bool ok,const char* name) {
    ++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",name);}
}
struct Logic : CoolingLogicBoundary {
    bool isServer() const override { return true; }
    int getGameStatus() override { return 1; }
};
struct ResponseScope {
    ResponsePhysicsManager responses;
    ResponsePhysicsManager* oldResponses=responsePhysicsManager;
    ResponseScope(){responsePhysicsManager=&responses;}
    ~ResponseScope(){responsePhysicsManager=oldResponses;}
};
struct Environment {
    PhysicsNodeFixture physics;
    ResponseScope responses;
    EffectBundleTemplate anchorTemplate;
    EffectBundleFixture anchor{&anchorTemplate};
    ExitGameQuery query;
    Logic logic;
    IGame* oldGame=game;
    IGameLogic* oldLogic=gameLogic;
    Environment(){game=&query;gameLogic=&logic;}
    ~Environment(){game=oldGame;gameLogic=oldLogic;}
};
struct TriggerReplay : Trigger {
    explicit TriggerReplay(const TriggerTemplate* t):Trigger(t){}
    ~TriggerReplay(){Object::destroy(false);}
    Vec3 position{};
    const Vec3& getAbsolutePosition() const override{return position;}
    int& lastTest(){return m_lastTestTick;}
    int& lastTrigger(){return m_lastTriggerTick;}
    int& seed(){return m_lastRandom;}
};
void area(){
    Environment environment;TriggerTemplate t;t.m_radius=5;TriggerReplay object(&t);
    check(!object.isInArea({3,4,0}),"081C20FF radius equality refused");
    check(object.isInArea({3,3,0}),"081C20FF inside radius");
    check(!object.isInArea({NAN,0,0}),"081C20DF unordered root refused");
    t.m_radius=NAN;check(!object.isInArea({0,0,0}),"081C20FB unordered radius refused");
}
void timer(){
    Environment environment;TriggerTemplate t;TriggerReplay object(&t);
    object.lastTest()=7;object.lastTrigger()=100;WorldPref::mTickCount=130;
    t.m_minimumTimeBetweenTriggering=2;object.updateOnTime();
    check(object.lastTest()==7,"081C2291 minimum interval refuses empty walk");
    t.m_minimumTimeBetweenTriggering=0;object.updateOnTime();
    check(object.lastTest()==130,"081C2376 empty walk stamps test tick");
    object.lastTest()=0;t.m_minimumTimeBetweenTriggering=2;WorldPref::mTickCount=131;
    object.updateOnTime();check(object.lastTest()==131,"081C2405 initial stamp precedes minimum refusal");
}
void probability(){
    Environment environment;TriggerTemplate t;TriggerReplay object(&t);
    t.m_chance=1;t.m_averageTimeBetweenTests=1;object.lastTest()=100;
    object.lastTrigger()=17;object.seed()=123;WorldPref::mTickCount=101;
    object.handleTrigger(nullptr,{0,0,0});
    check(object.lastTrigger()==101&&object.seed()==123,"081C24C0 certain probability dispatches without random draw");
    object.lastTrigger()=17;object.lastTest()=101;
    object.handleTrigger(nullptr,{0,0,0});
    check(object.lastTrigger()==17,"081C2436 nonpositive delta refuses");
    object.lastTest()=100;t.m_chance=0;object.handleTrigger(nullptr,{0,0,0});
    check(object.lastTrigger()==17&&object.seed()!=123,"081C24C0 zero probability draws then refuses");
}
}
int main(int argc,char** argv){
    return retail_seam::runFixtureBlocks(argc,argv,"trigger fixture",{
        {"area",area},{"timer",timer},{"probability",probability}},checks,failures);
}
#else
int main(){return 77;}
#endif
