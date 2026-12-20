// [TEMP] [CHOSEN, not recovered] Independent real-body blocks with the existing culler environment.
#if !defined(_WIN32)
#include "object_tick_state.h"
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "exit_game_query.h"
#include "callback_boundaries.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Game/Objects/Visual/LightSourceTemplate.h"
#include "../../BF2/Game/Common/PlayerAction.h"
#include "../../BF2/IO/Input/PlayerInput.h"
#include "../../BF2/Animation/BoneAnimation/CameraSpring.h"
#include "../../BF2/IO/Stream/MemStream.h"
#include "../../BF2/Core/System.h"
#include "../../BF2/Platform/MsvcRand.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include <cmath>
#include <cfenv>
#include <cstdio>
#include "fixture_blocks.h"
#include <limits>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__i386__) || defined(__x86_64__)
#include <xmmintrin.h>
#endif
using namespace retail_seam;
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace dice { namespace hfe { namespace world {
extern ResponsePhysicsManager* responsePhysicsManager;
} } }
namespace {
unsigned checks,failures;
void check(bool ok,const char* name) {
    ++checks;
    if (!ok) { ++failures; std::fprintf(stderr,"FAIL %s\n",name); }
}
struct Logic : CoolingLogicBoundary {
    unsigned added=0,removed=0;
    bool isServer() const override { return true; }
    int getGameStatus() override { return 1; }
    void addTargetObject(IObject*) override { ++added; }
    void removeTargetObject(IObject*) override { ++removed; }
};
struct ResponseScope {
    ResponsePhysicsManager responses;
    ResponsePhysicsManager* oldResponses=responsePhysicsManager;
    ResponseScope() { responsePhysicsManager=&responses; }
    ~ResponseScope() { responsePhysicsManager=oldResponses; }
};
struct Environment {
    PhysicsNodeFixture physics;
    // Install before the culler anchor, as in object_motion_fixture.
    ResponseScope responses;
    EffectBundleTemplate anchorTemplate;
    EffectBundleFixture anchor{&anchorTemplate};
    ExitGameQuery query;
    Logic logic;
    IGame* oldGame=game;
    IGameLogic* oldLogic=gameLogic;
    Environment() { game=&query; gameLogic=&logic; }
    ~Environment() { game=oldGame; gameLogic=oldLogic; }
};
template<class Base> struct ReplayObject : Base {
    template<class Template> explicit ReplayObject(const Template* t) : Base(t) {}
    ~ReplayObject() { Object::destroy(false); }
};
struct Flag : ReplayObject<Object> {
    explicit Flag(const IObjectTemplate* t) : ReplayObject<Object>(t) {}
    Vec3 position{}; unsigned calls=0;
    void setRelativePosition(const Vec3& value) override { position=value; ++calls; }
};
void input() {
    PlayerAction action;
    io::PlayerInput out{};
    for (int word=-32768;word<=32767;++word) {
        action.m_axis[0]=static_cast<short>(word);
        action.getAxis(out,0);
        // 08087FE1..08088054: exact signed word -> float, division, float store.
        volatile long double expected=static_cast<long double>(word)/100;
        check(out.inputs[0]==static_cast<float>(expected),"08087F70 signed axis decode");
    }
    io::PlayerInput sample{}; sample.mappingFlags=~0ULL; sample.flag=1;
    sample.inputs[0]=std::numeric_limits<float>::quiet_NaN();
    sample.inputs[1]=1; sample.inputs[8]=1; sample.inputs[40]=1;
    action.set(sample);
    check(action.m_axis[0]==0&&action.m_axis[1]==100,"08087ED0 unordered quantization and encoding");
    action.get(out);
    check(out.inputs[1]==1&&out.inputs[8]==1&&out.inputs[40]==1&&out.flag==1,
        "08088170 six axes then low and high buttons");
    out.mappingFlags=0; out.inputs[8]=7; out.setInput(io::PIFire,true);
    check(out.inputs[8]==7,"080889D0 unmapped bool retains input");
    out.setInputIsMapped(io::PIFire,true); out.setInput(io::PIFire,false);
    check(out.inputs[8]==0,"080889D0 exact bool conversion");
    io::Input<io::GameInputMap,74> menu{};
    const auto index=static_cast<io::GameInputMap>(73);
    menu.setInputIsMapped(index,true); menu.setInput(index,true);
    check(menu.inputs[73]==1,"084A1550 high game input aliases map bit nine");
}
void camera() {
    dice::anim::CameraSpring source,destination;
    source.look={FLT_EPSILON,0x1p-50f};
    source.amplitude={1,0,0};
    destination.amplitude={2,3,4};
    destination.merge(&source);
    check(destination.look.x==FLT_EPSILON&&destination.look.y==0x1p-50f,
        "0833E94F live look exceeds epsilon");
    check(destination.amplitude.x==1&&destination.amplitude.y==0,"0833E781 whole vector replacement");
    io::MemStream stream; stream.setSize(4096);
    destination.makeScript(static_cast<io::IMemStream*>(&stream));
    const std::string text(static_cast<char*>(stream.getPtr()),stream.getPosition());
    check(text.find("animationSystem.cameraSpring.look ")!=std::string::npos,"0833E0EC look script emission");
}
void controller() {
    float target=2;
    PController value(&target,.25f);
    proportionalValue(value)=0;
    value.update(1);
    check(proportionalValue(value)==.5f,"083B801E first proportional step");
    value.update(100);
    check(proportionalValue(value)==2,"083B8025 clamp to error");
    target=-2; value.update(100);
    check(proportionalValue(value)==-2,"083B8071 negative clamp");
    PController empty; empty.update(100);
    check(proportionalValue(empty)==0,"083B7FD0 absent target");
}
void controlPoint() {
    Environment environment;
    ControlPointTemplate t; captureLimits(t,{.25f,.75f});
    ReplayObject<ControlPoint> point(&t);
    SimpleObjectTemplate flagTemplate; Flag flag(&flagTemplate);
    captureFlag(point,&flag); capturePole(point)=4; captureCounter(point)=.5f;
    point.updateFlagPosition();
    check(flag.calls==1&&flag.position.y==2,"0816F562 stored flag position");
    captureCounter(point)=NAN; WorldPref::resetWorldTime(1.25);
    point.setTakeOverChangePerSecond(-1);
    check(captureRate(point)==-1&&captureTime(point)==1.25f,"0816ED2B unordered counter accepts rate");
    captureCounter(point)=0; point.setTakeOverChangePerSecond(-2);
    check(captureRate(point)==-1,"0816ED31 negative rate on empty point refused");
    captureCounter(point)=.5f; captureRate(point)=.01f;
    point.handleUpdate(NAN,0);
    check(std::isnan(captureCounter(point))&&std::isnan(flag.position.y)&&captureRate(point)==.01f,
        "0816EC42 unordered live counter does not raise neutralized event");
    captureFlag(point,nullptr);
}
void target() {
    Environment environment;
    TargetObjectTemplate t; targetLifetime(t,1,30);
    ReplayObject<TargetObject> object(&t);
    object.updateFlags(0,1);
    targetState(object,7,true,false,100,0);
    WorldPref::mTickCount=130; object.handleUpdate(0,0);
    check(object.getTargetActive(),"081C063F expiry equality retains target");
    WorldPref::mTickCount=131; object.handleUpdate(0,0);
    check(!object.getTargetActive()&&targetNotifies(object),"081C065B expired target notifies");
    object.updateActiveStatus(static_cast<TemplateMessage>(0),nullptr);
    // 081C07E2..081C07E9: an inactive target with the notification latch stays inactive.
    check(!object.getTargetActive()&&environment.logic.added==0,"081C07E9 expiry latch prevents activation");
    object.setTargetActive(false,false);
    object.updateActiveStatus(static_cast<TemplateMessage>(0),nullptr);
    check(object.getTargetActive()&&environment.logic.added==1,"081C07F8 activation registration");
    object.setTargetActive(false,false);
    check(environment.logic.removed==1,"081C0B85 deactivation unregisters");
}
void trigger() {
    Environment environment;
    TriggerTemplate t;
    ReplayObject<Trigger> object(&t);
    triggerSeed(object)=123; WorldPref::mTickCount=1;
    check(!object.tryRandomTrigger(NAN)&&triggerSeed(object)!=123,"081C251A unordered takes random arm");
    const int previous=triggerSeed(object);
    check(object.tryRandomTrigger(1)&&triggerSeed(object)==previous,"081C251C certain chance skips draw");
    t.setChance(NAN); check(std::isnan(t.m_chance),"081C291C unordered chance retained");
    object.executeTrigger(nullptr,{0,0,0},0);
    check(triggerStamp(object)==1,"081C2619 ignored index still stamps");
    t.m_minimumTimeBetweenTriggering=0; t.m_chance=0;
    object.updateOnEvent(static_cast<TriggerType>(0),nullptr);
    check(triggerSeed(object)==previous,"081C21AA zero chance deterministic same-tick draw");
}
void depot() {
    Environment environment;
    SupplyDepotTemplate t; t.m_initialAmmo={2}; t.m_workOnSoldiers=false;
    ReplayObject<SupplyDepot> object(&t);
    check(depotAmmo(object).size()==1&&depotAmmo(object)[0]==2&&depotAmmoTime(object)[0]==0,
        "081B9315/93FE constructor storage");
    depotAmmo(object)[0]=9; depotAmmoTime(object)[0]=7;
    object.reset();
    check(depotAmmo(object)[0]==2&&depotAmmoTime(object)[0]==0,"081BB3F3/41E reset storage");
    check(depotTime(object)>=0&&depotTime(object)<1,"081BB4B8 reset divides remainder by thirty");
    // 081BA69B: equality refuses before SupplyDepot::update or its service calls.
    depotTime(object)=1; t.m_updateInterval=.5f;
    WorldPref::resetWorldTime(1.5); object.handleUpdate(0,0);
    check(depotTime(object)==1,"081BA69F update interval equality refused");
}
void light() {
    Environment environment;
    LightSourceTemplate t;
    ReplayObject<LightSource> object(&t);
    object.setAttenuationIntensity(-1); check(object.getAttenuationIntensity()==0,"082B0791 lower clamp");
    object.setAttenuationIntensity(NAN); check(std::isnan(object.getAttenuationIntensity()),"082B0797 unordered intensity");
    object.setAttenuationIntensity(1); object.setAttenuationRange2(10); object.setConeAngle2(45);
    check(object.getSpotlightFrustum()!=nullptr&&!lightDirty(object),"082B16B0 dirty frustum refresh");
    object.setAttenuationRange2(20);
    check(lightDirty(object),"082B0DEC range write dirties frustum");
    object.updateFlags(0,1); check(object.getVisualBoundingRadius()==20,"082B09BC virtual range forwarding");
    t.setProjectorExplicitMask({2,3,4});
    const auto mask=object.getProjectorMask();
    check(mask.x==2&&mask.y==3&&mask.z==4&&mask.w==1,"082B188E/18A6/18C0 explicit mask queries");
    t.setAffectingType(1); object.setEnabled(true);
    object.handleFrameUpdate(0); check(object.getEnabled(),"082B092A first burst frame");
    object.handleFrameUpdate(0); check(!object.getEnabled(),"082B0937 second burst frame disables");
}
void config() {
    const auto scalar=configScalar("2.25");
    check(scalar.valid&&scalar.scalar==2.25f&&scalar.text=="2.250000","0814D08E atof then float store");
    const auto vector=configVector("3/4/no");
    check(!vector.valid&&vector.vector.x==3&&vector.vector.y==4&&vector.vector.z==9,
        "0814D0CD partial vector parse retained");
#if defined(__i386__) || defined(__x86_64__)
    for (int rounding : {FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO}) {
        // Keep x87 and SSE in the same mode: GCC may fold the named store
        // of a widened double into a single scalar conversion.
        std::fesetround(rounding);
        // 0814D093: the exactly representable double midpoint rounds only on FSTP.
        const auto midpoint=configScalar("1.000000059604644775390625");
        const float expected=rounding==FE_UPWARD?1.00000011920928955078125f:1.0f;
        check(midpoint.scalar==expected,"0814D093 x87 parser-result store");
    }
#endif
}
}
int main(int argc,char** argv) {
    return retail_seam::runFixtureBlocks(argc,argv,"object tick fixture",{
#define BLOCK(name) {#name,name}
        BLOCK(input),BLOCK(camera),BLOCK(controller),BLOCK(controlPoint),BLOCK(target),BLOCK(trigger),BLOCK(depot),BLOCK(light),BLOCK(config)
#undef BLOCK
    },checks,failures);
}
#else
int main() { return 77; }
#endif
