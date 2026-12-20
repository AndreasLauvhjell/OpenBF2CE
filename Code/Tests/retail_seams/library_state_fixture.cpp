// [TEMP] [CHOSEN, not recovered] Content-free real RNG and sound-state bodies.
#include <cstdio>
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
#include "normal_random.h"
#include "system_clock.h"
#include "member_access.h"
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "exit_game_query.h"
#include "callback_boundaries.h"
#include "refill_player_boundary.h"
#include "fixture_blocks.h"
#include "../../BF2/Core/EventManager.h"
#include "../../BF2/Core/Ids.h"
#include "../../BF2/Core/System.h"
#include "../../BF2/AI/AIDLL/AI/Main/CommonSingletonServer.h"
#include "../../BF2/Game/GameLogic/GameLogicCollision.h"
#include "../../BF2/Game/Objects/Base/Camera.h"
#include "../../BF2/Game/Objects/Base/Bundle.h"
#include "../../BF2/Game/Objects/Base/BundleTemplate.h"
#include "../../BF2/Game/Objects/Game/LadderContainer.h"
#include "../../BF2/Game/Objects/Game/UAVVehicle.h"
#include "../../BF2/Game/Objects/Game/UAVVehicleManager.h"
#include "../../BF2/Game/Objects/Game/GrapplingHookRope.h"
#include "../../BF2/Game/Objects/Game/DestroyableWindowsBundle.h"
#include "../../BF2/Game/Objects/GrapplingHookRopeTemplate.h"
#include "../../BF2/Game/Objects/Game/RopeLink.h"
#include "../../BF2/Game/Objects/Game/Zipline.h"
#include "../../BF2/Game/Objects/Game/ZiplineContainer.h"
#include "../../BF2/Game/Objects/Projectiles/GenericProjectile.h"
#include "../../BF2/Game/Objects/Projectiles/GenericProjectileTemplate.h"
#include "../../BF2/Game/Objects/RemoteControlledObjectTemplate.h"
#include "../../BF2/Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../BF2/Animation/BoneAnimation/AnimationSystem.h"
#include "../../BF2/Animation/BoneAnimation/RagDoll.h"
#include "../../BF2/Animation/BoneAnimation/RagDollTemplate.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Game/Objects/Fx/GroundEffectBundle.h"
#include "../../BF2/Geom/ParticleSystem/ParticleSystemManager.h"
#include "../../BF2/Game/Objects/EngineTemplate.h"
#include "../../BF2/Game/Objects/Game/EngineBase.h"
#include "../../BF2/Game/Objects/Visual/LightSource.h"
#include "../../BF2/Game/Objects/Visual/LightSourceTemplate.h"
#include "../../BF2/Game/Objects/Game/SupplyObject.h"
#include "../../BF2/Game/Objects/Game/SupplyDepot.h"
#include "../../BF2/Game/Objects/Game/PlayerControlObject.h"
#include "../../BF2/Game/Objects/PlayerControlObjectTemplate.h"
#include "../../BF2/Game/Objects/GameLogicComp/ArmorGLComp.h"
#include "../../BF2/Game/Objects/GameLogicComp/ArmorGLCompTemplate.h"
#include "../../BF2/Game/Objects/Game/ControlPoint.h"
#include "../../BF2/Game/Objects/ControlPointTemplate.h"
#include "../../BF2/Game/Objects/Game/Triggerable.h"
#include "../../BF2/Game/Objects/TemplateLeaves.h"
#include "../../BF2/Game/Objects/ObjectLayoutAccess.h"
#include "../../BF2/Game/Utility/Vars.h"
#include "../../BF2/Scene/Object/PlayerManager.h"
#include "../../BF2/Scene/Object/ObjectManager.h"
#include "../../BF2/Physics/MaterialManager.h"
#include "../../BF2/Physics/HeightmapCluster.h"
#include "../../BF2/Physics/PhysicsNode.h"
#include "../../BF2/Physics/CollisionMesh.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include "../../BF2/Sound/EngineSound.h"
#include "../../BF2/Sound/EngineSoundTemplate.h"
#include "../x87_reference/library_policy_oracle.h"
#include <cfenv>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <list>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
using namespace dice::hfe;
using namespace dice::hfe::world;
using WorldPlayer=dice::hfe::world::IPlayer;
namespace dice { namespace hfe { bf2x87::Real randomNormalExtended(Random&); namespace world {
extern ResponsePhysicsManager* responsePhysicsManager;
extern IBase* materialManager;
extern IBase* heightmapCluster;
} } }
namespace retail_seam { namespace access {
using UavVehicles=UAVVehicle*[2];
RETAIL_MEMBER(UavManagedVehicles,UAVVehicleManager,UavVehicles,m_uavVehicles)
RETAIL_MEMBER(UavTurnRate,UAVVehicle,float,m_turnRate)
RETAIL_MEMBER(UavTeam,UAVVehicle,int,m_team)
RETAIL_MEMBER(SoundSwayTime,EngineSound,float,m_swayTime)
RETAIL_MEMBER(SoundLastGear,EngineSound,int,m_lastGear)
RETAIL_MEMBER(SoundNoiseCountdown,EngineSound,int,m_noiseCountdown)
RETAIL_MEMBER(SoundAudioRpm,EngineSound,float,m_audioRpm)
RETAIL_MEMBER(DirectionLightDirty,LightSource,bool,m_lightDirty)
RETAIL_MEMBER(DirectionAbsoluteDirty,LightSource,bool,m_absoluteDirectionDirty)
RETAIL_MEMBER(CameraShakeX,Camera,float,m_soldierShakeX)
RETAIL_MEMBER(CameraShakeY,Camera,float,m_soldierShakeY)
RETAIL_MEMBER(MovingTargetState,TriggerableTarget,int,m_state)
RETAIL_MEMBER(MovingTargetCycles,TriggerableTarget,int,m_cyclesRemaining)
RETAIL_MEMBER(MovingTargetDelay,TriggerableTarget,float,m_delay)
RETAIL_MEMBER(MovingTargetCurrent,TriggerableTarget,Vec3,m_current)
RETAIL_MEMBER(MovingTargetFinish,TriggerableTarget,Vec3,m_finish)
RETAIL_MEMBER(MovingTargetStart,TriggerableTarget,Vec3,m_startPoint)
RETAIL_MEMBER(MovingTargetEnd,TriggerableTarget,Vec3,m_endPoint)
RETAIL_MEMBER(MovingTargetDirection,TriggerableTarget,Vec3,m_direction)
RETAIL_MEMBER(ExitLadderDirty,Ladder,bool,m_boundsDirty)
RETAIL_MEMBER(ExitLadderTop,Ladder,float,m_absoluteTop)
RETAIL_MEMBER(ExitLadderBottom,Ladder,float,m_absoluteBottom)
RETAIL_MEMBER(CameraLadderOwner,LadderContainer,Ladder*,m_ladder)
RETAIL_MEMBER(ProbeClimbingUp,LadderContainer,bool,m_climbingUp)
using RopeParticles=std::vector<RopeParticle>;
using RopeLinks=std::vector<RopeLink*>;
RETAIL_MEMBER(PullParticles,GrapplingHookRope,RopeParticles,m_particles)
RETAIL_MEMBER(PullLinks,GrapplingHookRope,RopeLinks,m_ropeLinks)
RETAIL_MEMBER(PullOrigin,GrapplingHookRope,Vec3,m_creationPosition)
RETAIL_MEMBER(PullDirection,GrapplingHookRope,Vec3,m_creationDirection)
RETAIL_MEMBER(PullHookPosition,GrapplingHookRope,Vec3,m_hookPosition)
RETAIL_MEMBER(PullHook,GrapplingHookRope,RopeParticle*,m_hookParticle)
RETAIL_MEMBER(PullStop,GrapplingHookRope,RopeParticle*,_particle1C4)
RETAIL_MEMBER(PullPending,GrapplingHookRope,bool,_byte20C)
RETAIL_MEMBER(DismountLift,GrapplingHookRope,float,_float208)
RETAIL_MEMBER(LinkAttachMovement,GrapplingHookRopeTemplate,float,m_linkAttachMovement)
RETAIL_MEMBER(LinkAttachTime,GrapplingHookRopeTemplate,float,m_linkAttachTime)
RETAIL_MEMBER(AnimationZipline,ZiplineContainer,Zipline*,m_zipline)
RETAIL_MEMBER(AnimationStart,ZiplineContainer,Vec3,m_traversalStart)
RETAIL_MEMBER(AnimationEnd,ZiplineContainer,Vec3,m_traversalEnd)
RETAIL_MEMBER(AnimationMotion,ZiplineContainer,Vec3,m_motion)
RETAIL_MEMBER(UpdateRefresh,ZiplineContainer,float,m_positionRefreshTimer)
RETAIL_MEMBER(UpdateSlopeSpeed,ZiplineContainer,float,m_slopeSpeed)
RETAIL_MEMBER(UpdateSlopeMotion,ZiplineContainer,Vec3,m_accumulatedSlopeMotion)
RETAIL_MEMBER(AttachStart,RopeLink,RopeParticle*,m_startParticle)
RETAIL_MEMBER(AttachEnd,RopeLink,RopeParticle*,m_endParticle)
RETAIL_MEMBER(AttachDirection,RopeLink,int,m_climbDirection)
struct PullMethod{using Type=void (GrapplingHookRope::*)();friend Type member(PullMethod);};
template struct Expose<PullMethod,&GrapplingHookRope::pullBackRope>;
struct PullCollisionMethod{using Type=void (GrapplingHookRope::*)();friend Type member(PullCollisionMethod);};
template struct Expose<PullCollisionMethod,&GrapplingHookRope::handleLinkCollision>;
struct DismountMethod{using Type=Vec3 (GrapplingHookRope::*)(const Vec3&,const Vec3&,const RopeLink&);friend Type member(DismountMethod);};
template struct Expose<DismountMethod,&GrapplingHookRope::getDismountPosition>;
struct AttachMethod{using Type=RopeAngleScalar (GrapplingHookRope::*)(int);friend Type member(AttachMethod);};
template struct Expose<AttachMethod,&GrapplingHookRope::findAttachAngle>;
using LinkIterator=std::vector<RopeLink*>::iterator;
struct EntryHeightMethod{using Type=int (GrapplingHookRope::*)(LinkIterator,int,float,float,float);friend Type member(EntryHeightMethod);};
template struct Expose<EntryHeightMethod,&GrapplingHookRope::findLinkIndexWithinHeightRange>;
struct EntryRunMethod{using Type=int (GrapplingHookRope::*)(LinkIterator,int);friend Type member(EntryRunMethod);};
template struct Expose<EntryRunMethod,&GrapplingHookRope::findUnclimbableIndexFromLink>;
} }
namespace {
unsigned checks,failures;
void check(bool value,const char* text)
{ ++checks; if(!value){++failures;std::fprintf(stderr,"FAIL %s\n",text);} }
unsigned bits(float value) { unsigned result;std::memcpy(&result,&value,4);return result; }
int signedBits(unsigned value) { int result;std::memcpy(&result,&value,4);return result; }
void equal(long double actual,long double expected,const char* text)
{ check(actual==expected || (std::isnan(actual)&&std::isnan(expected)),text); }
unsigned raw(unsigned& seed)
{
    // 08166DA2..08166E13 and 08166E16..08166E8D: two signed-half steps.
    for(unsigned factor : {24112u,26143u})
    {
        const unsigned low=(seed&65535u)*factor;
        const int high=(signedBits(seed)>>16)*int(factor);
        const int carry=(signedBits(low)>>16)+high;
        unsigned value=(low&65535u)+((unsigned(carry)&32767u)<<16)+unsigned(carry>>15);
        const unsigned reduced=value-0x7fffffffu;
        seed=signedBits(reduced)<0?value:reduced;
    }
    return seed;
}
long double normalOracle(unsigned& seed,float& cached)
{
    volatile long double first,second,radius;
    do
    {
        const unsigned a=((raw(seed)>>7)|1u)+1u;
        const unsigned b=((raw(seed)>>7)|1u)+1u;
        volatile float af=(float)signedBits(a),bf=(float)signedBits(b);
        volatile long double unit=(long double)af*0x1p-24L;
        first=unit+unit;first=first-1.0L;
        unit=(long double)bf*0x1p-24L;
        second=unit+unit;second=second-1.0L;
        volatile long double aa=first*first,bb=second*second;
        radius=aa+bb;
    }while(radius>1.0L);
    // 08166EE6..08166F18: LOG gets the stored double; scale is float.
    volatile double argument=(double)radius;
    volatile float firstCopy=(float)first,secondCopy=(float)second;
    unsigned long long argumentBits;double copied=argument;std::memcpy(&argumentBits,&copied,8);
    const auto bytes=x87ref::candidate(x87ref::Op::Log,
        {x87ref::fromIEEE(argumentBits,64),{}}).value.bytes();
    long double logarithm=0;std::memcpy(&logarithm,bytes.data(),10);
    volatile long double quotient=logarithm*-2.0L;quotient=quotient/(long double)argument;
    long double root;
    __asm__ volatile("fsqrt":"=t"(root):"0"(quotient));
    if(std::isnan(root)) { volatile double fallback=(double)quotient;root=std::sqrt(fallback); }
    volatile float scale=(float)root;
    cached=(float)((long double)secondCopy*(long double)scale);
    return (long double)firstCopy*(long double)scale;
}
void randomCases()
{
    for(int rounding : {FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO})
    {
        std::fesetround(rounding);
        for(unsigned seed : {1u,17u,12345u,0x80000000u,0xffffffffu})
        {
            retail_seam::setNormalRandomCache(false,0);
            Random actual;actual.m_seed=seed;
            unsigned expectedSeed=seed;float cached;
            const long double expected=normalOracle(expectedSeed,cached);
            equal(randomNormalExtended(actual),expected,"08166F31 live first normal product");
            check(actual.m_seed==expectedSeed,"08166EA5 final seed");
            bool valid;float cacheValue;retail_seam::normalRandomCache(valid,cacheValue);
            check(valid && bits(cacheValue)==bits(cached),"08166F2B cached float");
            Random other;other.m_seed=77;
            check(bits(other.getNormal())==bits(cached) && other.m_seed==77,"08166D84 shared cache consumes no draw");
        }
    }
}
struct Logic : CoolingLogicBoundary {
    mutable std::map<unsigned int,IObject*> points;
    mutable std::map<unsigned int,IObject*> pcos;
    unsigned damageCalls=0,healCalls=0;Vec3 damageDirection{},damageSource{};float damageAmount=0,healAmount=0;
    bool isServer() const override { return true; }
    std::map<unsigned int,IObject*>* getControlPointMap() const override { return &points; }
    std::map<unsigned int,IObject*>* getPcoMap() const override { return &pcos; }
    bool giveDamage(IObject*,float amount,WorldPlayer*,std::list<WeakPtr<WorldPlayer>>*,IObject*,int,IObject*,IObject*,
                    Vec3 source,Vec3 direction,int type,bool first,bool second,bool third) override
    {
        ++damageCalls;damageAmount=amount;damageSource=source;damageDirection=direction;
        check(type==12 && !first && second && !third,"081BE63D supply damage policy arguments");return true;
    }
    bool heal(IObject*,float amount,WorldPlayer*,int material,int type,float*,bool first,bool second) override
    {
        ++healCalls;healAmount=amount;
        check(material==73 && type==24 && !first && !second,"081BE45D supply healing policy arguments");return false;
    }
};
struct ResponseScope {
    ResponsePhysicsManager responses;
    ResponsePhysicsManager* old=responsePhysicsManager;
    ResponseScope(){responsePhysicsManager=&responses;}
    ~ResponseScope(){responsePhysicsManager=old;}
};
// The existing object fixture's node, response and culler setup, followed by
// the existing sampler fixture's event and animation-template services.
struct Environment {
    retail_seam::PhysicsNodeFixture physics;
    ResponseScope responses;
    EffectBundleTemplate anchorTemplate;
    retail_seam::EffectBundleFixture anchor{&anchorTemplate};
    retail_seam::ExitGameQuery query;
    Logic logic;
    EventManager events;
    dice::anim::AnimationSystemTemplateManager* animations;
    IGame* oldGame=game;
    IGameLogic* oldLogic=gameLogic;
    EventManager* oldEvents=eventManager;
    dice::anim::AnimationSystemTemplateManager* oldAnimations=dice::anim::animationSystemTemplateManager;
    Environment(){
        game=&query;gameLogic=&logic;eventManager=&events;
        // Like sampler_fixture's FireEnvironment: construction registers a
        // listener, so publish events first and keep them until after deletion.
        animations=new dice::anim::AnimationSystemTemplateManager;
        dice::anim::animationSystemTemplateManager=animations;
    }
    ~Environment(){delete animations;dice::anim::animationSystemTemplateManager=oldAnimations;eventManager=oldEvents;gameLogic=oldLogic;game=oldGame;}
};
struct EngineReceiver : EngineBase {
    explicit EngineReceiver(const EngineTemplate* t):EngineBase(t){}
    ~EngineReceiver(){Object::destroy(false);}
    void gear(int value){m_gear=value;}
};
struct Clock : System {
    EngineSoundTemplate* settings=nullptr;
    unsigned calls=0;
    double time=.123456789;
    static Clock* current;
    static void read() {
        ++current->calls;
        // Force a reload after the clock call, as at 083F242F.
        current->settings->m_swayFrequencyFirst=.1234567f;
        current->settings->m_swayFrequencyLast=137.9f;
    }
};
Clock* Clock::current;
void soundCases()
{
    using namespace retail_seam::access;
    Environment environment;
    EngineTemplate objectTemplate;
    EngineReceiver engine(&objectTemplate);
    EngineSoundTemplate settings;
    Clock clock;clock.settings=&settings;
    Clock::current=&clock;
    retail_seam::setSystemClock(123456789,1000000000,&Clock::read);
    System* previous=g_system;g_system=&clock;
    EngineSound sound(&objectTemplate,&engine,&engine,&settings,nullptr);
    settings.m_swayTimeFirst=.1234567f;settings.m_swayTimeLast=.99999994f;
    settings.m_swayAmplitudeFirst=.0314159f;settings.m_swayAmplitudeLast=.1234567f;
    for(int gear : {4,2})
    {
        engine.gear(gear);
        const bool down=gear==2;
        volatile long double factor=(long double)(float)(gear-1)/5.0L;
        volatile long double difference=(long double)settings.m_swayTimeLast-settings.m_swayTimeFirst;
        volatile long double product=factor*difference;
        volatile float time=(float)((long double)settings.m_swayTimeFirst+product);
        difference=(long double)settings.m_swayAmplitudeLast-settings.m_swayAmplitudeFirst;
        product=difference*(long double)(float)gear;product=product+(long double)settings.m_swayAmplitudeFirst;
        volatile long double amplitude=product*(long double)time;
        if(down)amplitude=amplitude*.5L;
        volatile float storedAmplitude=(float)amplitude,storedClock=(float)clock.time;
        const float remainder=std::fmod(storedClock,6.2831855f);
        volatile long double phase=(long double)remainder*(long double).85000002f;
        difference=(long double)137.9f-(long double).1234567f;
        product=difference*(long double)(float)gear;product=product+(long double).1234567f;
        volatile float argument=(float)(phase*product);
        volatile long double sine=library_policy_oracle::extended(x87ref::Op::ScalarSin,argument);
        const long double expected=sine*(long double)storedAmplitude;
        const long double actual=sound.updateSwayEffect(!down);
        equal(actual,expected,"083F2449 live sway return / clock reload");
        check(bits(sound.*member(SoundSwayTime{}))==bits(time),"083F23BE duration state");
        check(sound.*member(SoundLastGear{})==gear,"083F23B2 gear state");
    }
    check(clock.calls==2,"083F2415 exactly one clock per active sway");
    sound.*member(SoundSwayTime{})=-1;
    equal(sound.updateSwayEffect(true),0,"083F2465 expired sway");
    sound.*member(SoundSwayTime{})=std::numeric_limits<float>::quiet_NaN();
    equal(sound.updateSwayEffect(true),0,"083F23D8 unordered sway returns zero");
    check(clock.calls==2,"inactive and unordered sway skip the clock");
    sound.*member(SoundSwayTime{})=-1;
    sound.*member(SoundNoiseCountdown{})=std::numeric_limits<int>::min();
    equal(sound.updateAudioRpm(false,0,0),0,"083F20C1 zero target snap");
    check(sound.*member(SoundNoiseCountdown{})==std::numeric_limits<int>::max(),"083F206B countdown wraps");
    g_system=previous;
    retail_seam::setSystemClock(0,1);
}
struct LightReceiver : LightSource {
    explicit LightReceiver(const LightSourceTemplate* t):LightSource(t){}
    ~LightReceiver(){Object::destroy(false);}
};
void lightCases()
{
    using namespace retail_seam::access;
    Environment environment;
    LightSourceTemplate objectTemplate;
    LightReceiver light(&objectTemplate);
    light.*member(DirectionLightDirty{})=false;
    light.*member(DirectionAbsoluteDirty{})=false;
    light.setDirection({1,.000245f,0});
    const Vec3 near=light.getDirection();
    check(near.x==1 && bits(near.y)==bits(.000245f),"082B0A39 near-unit difference uses its own float store");
    check(light.*member(DirectionLightDirty{}) && light.*member(DirectionAbsoluteDirty{}),"082B0A60 direction dirty flags");
    light.setDirection(light.getDirection());
    check(bits(light.getDirection().y)==bits(near.y),"082B09F6 aliased input capture");
    light.setDirection({3,4,0});
    check(bits(light.getDirection().x)==bits(.6f) && bits(light.getDirection().y)==bits(.8f),"082B0A89 reciprocal stays live");
    light.setDirection({std::numeric_limits<float>::quiet_NaN(),0,0});
    check(std::isnan(light.getDirection().x) && std::isnan(light.getDirection().y) &&
          std::isnan(light.getDirection().z),"082B0A45 unordered magnitude reaches root normalization");
}
void ragdollCases()
{
    Environment environment;
    dice::anim::RagDollTemplate pose;
    pose.m_particleIndexes[31]=0;pose.m_particleIndexes[1]=1;pose.m_particleIndexes[6]=2;
    dice::anim::RagDoll body(pose);
    body.m_particles.emplace_back(Vec3{0,0,0},31,1,.1f);
    body.m_particles.emplace_back(Vec3{.99999994f,0,0},1,1,.1f);
    body.m_particles.emplace_back(Vec3{0,0,0},6,1,.1f);
    std::fesetround(FE_UPWARD);
    const Vec3 near=body.getRight();
    check(bits(near.x)==bits(.99999994f),"08346123 signed near-unit store precedes FABS");
    std::fesetround(FE_TONEAREST);
    body.m_particles[1].m_position={-1,0,0};body.m_particles[2].m_position={0,1,0};
    const Vec3 right=body.getRight(),forward=body.getForward(),up=body.getUp();
    check(forward.x==0 && forward.y==0 && forward.z==-1,"08345F85 forward cross-product orientation");
    // Both stored body vectors are crossed before the up vector's live norm.
    volatile long double x=(long double)right.y*forward.z-(long double)right.z*forward.y;
    volatile long double y=(long double)right.z*forward.x-(long double)right.x*forward.z;
    volatile long double z=(long double)right.x*forward.y-(long double)right.y*forward.x;
    volatile long double squared=y*y+x*x;squared=z*z+squared;
    long double length;__asm__ volatile("fsqrt":"=t"(length):"0"(squared));
    volatile long double inverse=1.0L/length;
    check(bits(up.x)==bits((float)(x*inverse)) && bits(up.y)==bits((float)(y*inverse)) &&
          bits(up.z)==bits((float)(inverse*z)),"08346207..083462B5 stored vectors, live up cross and norm");
}
struct SupplyReceiver : SupplyObject {
    explicit SupplyReceiver(const SupplyObjectTemplate* t):SupplyObject(t){}
    ~SupplyReceiver(){Object::destroy(false);}
    std::string* trace=nullptr;
    Vec3 position{0,0,0};
    const Vec3& getAbsolutePosition() const override { *trace+='S';return position; }
};
struct PointReceiver : ControlPoint {
    explicit PointReceiver(const ControlPointTemplate* t):ControlPoint(t){}
    ~PointReceiver(){Object::destroy(false);}
    std::string* trace=nullptr;
    Vec3 position{0,0,0};int team=0;
    void* queryInterface(unsigned id) const override { *trace+='Q';return ControlPoint::queryInterface(id); }
    const Vec3& getAbsolutePosition() const override { *trace+='C';return position; }
    int getTeam() override { *trace+='T';return team; }
};
void supplyCases()
{
    Environment environment;
    std::string trace;
    SupplyObjectTemplate objectTemplate;SupplyReceiver supply(&objectTemplate);
    ControlPointTemplate pointTemplate;PointReceiver first(&pointTemplate),second(&pointTemplate);
    supply.trace=first.trace=second.trace=&trace;
    first.position={1,1,0};first.team=1;second.position={1,.99999994f,0};second.team=2;
    environment.logic.points={{1,&first},{2,&second}};
    check(supply.updateTeamFromClosestCP()==2,"081BEE28 live root can beat a rounded previous threshold");
    check(trace=="QSCTQSCT","081BEDAF supply position precedes each control-point position");
}
struct Occupant : RefillPlayerBoundary {
    IObject* vehicle=nullptr;bool alive=true;
    bool getIsAlive() const override { return alive; }
    IObject* getDefaultVehicle() override { return vehicle; }
    int getTeam() const override { return 0; }
};
struct Players : PlayerManager {
    std::list<WorldPlayer*> players;
    const std::list<WorldPlayer*>& getPlayers() override { return players; }
};
struct VehicleReceiver : Object {
    explicit VehicleReceiver(const IObjectTemplate* t):Object(t){}
    ~VehicleReceiver(){Object::destroy(false);}
    std::string* trace=nullptr;Vec3 position{1,1,0};
    const Vec3& getAbsolutePosition() const override { *trace+='V';return position; }
};
struct TriggerReceiver : Triggerable {
    explicit TriggerReceiver(const TriggerableTemplate* t):Triggerable(t){}
    ~TriggerReceiver(){Object::destroy(false);}
    std::string* trace=nullptr;Vec3 position{0,0,0};
    const Vec3& getAbsolutePosition() const override { *trace+='T';return position; }
};
void occupiedCases()
{
    Environment environment;
    std::string trace;
    TriggerableTemplate objectTemplate;TriggerReceiver trigger(&objectTemplate);
    SimpleObjectTemplate vehicleTemplate;VehicleReceiver vehicle(&vehicleTemplate);
    trigger.trace=vehicle.trace=&trace;
    Occupant player;player.vehicle=&vehicle;
    Players players;players.players={&player};PlayerManager* previous=playerManager;playerManager=&players;
    // 081C55FC compares the stored radius with the live SQRT(2), not its float copy.
    objectTemplate.m_radius=0x1.6a09e6p+0f;
    check(!trigger.isOccupied(),"081C5600 radius below live root refuses");
    check(trace=="TV","081C556F trigger position precedes vehicle position");
    trace.clear();
    check(!trigger.checkTriggerableArea() && trace=="TV",
          "081C53BD activation radius below live root refuses");
    trace.clear();
    check(!trigger.isInArea(vehicle.position) && trace=="T",
          "081C568B strict area radius below live root refuses");
    objectTemplate.m_radius=std::nextafter(objectTemplate.m_radius,INFINITY);
    check(trigger.isOccupied(),"081C5606 radius above live root accepts");
    check(trigger.checkTriggerableArea(),"081C53F9 type-three activation accepts live distance");
    check(trigger.isInArea(vehicle.position),"081C568F strict area radius above live root accepts");
    vehicle.position.x=std::numeric_limits<float>::quiet_NaN();
    check(!trigger.isOccupied(),"081C5600 unordered radius comparison refuses");
    check(!trigger.checkTriggerableArea(),"081C53C1 unordered activation radius refuses");
    check(!trigger.isInArea(vehicle.position),"081C568F unordered strict area radius refuses");
    player.alive=false;trace.clear();
    check(!trigger.isOccupied() && trace.empty(),"081C551D dead player skips object callbacks");
    playerManager=previous;
}
struct DepotReceiver : SupplyDepot {
    explicit DepotReceiver(const SupplyDepotTemplate* t):SupplyDepot(t){}
    ~DepotReceiver(){Object::destroy(false);}
    std::string* trace=nullptr;
    const Vec3& getAbsolutePosition() const override { *trace+='D';return Vec3::getZero(); }
};
struct DepotVehicle : PlayerControlObject {
    explicit DepotVehicle(const PlayerControlObjectTemplate* t):PlayerControlObject(t){}
    ~DepotVehicle(){Object::destroy(false);}
    std::string* trace=nullptr;Vec3 position{1,1,0};unsigned reloadQueries=0;
    std::map<int,IPlayerControlObject*> seats;
    const Vec3& getAbsolutePosition() const override { *trace+='V';return position; }
    int getTeam() override { return 0; }
    std::map<int,IPlayerControlObject*>* getPcos() override { ++reloadQueries;return &seats; }
};
void depotCases()
{
    Environment environment;std::string trace;
    SupplyDepotTemplate objectTemplate;objectTemplate.addAmmoType(1,10,1,0);
    objectTemplate.m_healRate=0;objectTemplate.m_workOnSoldiers=false;
    DepotReceiver depot(&objectTemplate);depot.trace=&trace;
    // Prepare available ammo through the real update path before enabling scans.
    depot.update(1);objectTemplate.m_workOnSoldiers=objectTemplate.m_workOnVehicles=true;
    PlayerControlObjectTemplate vehicleTemplate;DepotVehicle vehicle(&vehicleTemplate);vehicle.trace=&trace;
    Occupant player;player.vehicle=&vehicle;Players players;players.players={&player};
    PlayerManager* previous=playerManager;playerManager=&players;
    environment.logic.pcos={{1,&vehicle}};
    for(bool vehicles:{false,true})
    {
        objectTemplate.m_radius=0x1.6a09e6p0f;trace.clear();const unsigned before=vehicle.reloadQueries;
        if(vehicles)depot.workOnVehicles();else depot.workOnSoldiers();
        check(vehicle.reloadQueries==before && trace=="DV","081BA3BC/081BA5FD live root above radius refuses");
        objectTemplate.m_radius=std::nextafter(objectTemplate.m_radius,INFINITY);trace.clear();
        if(vehicles)depot.workOnVehicles();else depot.workOnSoldiers();
        check(vehicle.reloadQueries==before+1 && trace=="DV","081BA40D/081BA648 admitted reload after position callbacks");
        vehicle.position.x=std::numeric_limits<float>::quiet_NaN();
        if(vehicles)depot.workOnVehicles();else depot.workOnSoldiers();
        check(vehicle.reloadQueries==before+2,"081BA3C0/081BA601 unordered distance admits");
        vehicle.position.x=1;
    }
    playerManager=previous;
}
struct HealingArmor : ArmorGLComp {
    explicit HealingArmor(ArmorGLCompTemplate* t):ArmorGLComp(t){}
    Logic* replacement=nullptr;unsigned calls=0;
    float getHitPoints() override { ++calls;gameLogic=replacement;return 10; }
};
struct HealingTarget : VehicleReceiver {
    explicit HealingTarget(const IObjectTemplate* t):VehicleReceiver(t){}
    ~HealingTarget(){m_armorComponent=nullptr;}
    void armor(IObjectComponent* value){m_armorComponent=value;}
};
void healingCases()
{
    Environment environment;Logic replacement;std::string trace;
    struct Settings : SupplyObjectTemplate { Settings(){damageSpeed=5;healSpeed=10;} } objectTemplate;
    SupplyReceiver supply(&objectTemplate);supply.trace=&trace;
    SimpleObjectTemplate targetTemplate;HealingTarget target(&targetTemplate);target.trace=&trace;target.position={3,4,0};
    ArmorGLCompTemplate armorTemplate;HealingArmor armor(&armorTemplate);armor.replacement=&replacement;target.armor(&armor);
    supply.heal(&target);
    check(armor.calls==1 && trace=="SVS","081BE3EE/081BE4C6/081BE4D3/081BE5F5 armor and position callback order");
    check(environment.logic.damageCalls==1 && environment.logic.healCalls==1 && !replacement.damageCalls && !replacement.healCalls,
          "081BE3CC retains entry game-logic receiver across callbacks");
    check(environment.logic.damageAmount==1 && environment.logic.healAmount==2,"081BE686/081BE490 stored fifth-second amounts");
    check(bits(environment.logic.damageDirection.x)==bits(.6f) && bits(environment.logic.damageDirection.y)==bits(.8f)
          && environment.logic.damageDirection.z==0,"081BE6AD/081BE6C5/081BE6CB normalized live damage direction");
    gameLogic=&environment.logic;
}
void collisionFrameCases()
{
    const Vec3 position{3,4,5},up{0,2,0},normal{0,0,1};
    const Mat4& frame=GameLogicCollision::getCollisionEffectTransformation(position,up,normal);
    check(frame.m[0]==-1 && frame.m[1]==0 && frame.m[2]==0,"080DF2DA normalized cross axis");
    check(frame.m[4]==0 && frame.m[5]==1 && frame.m[6]==0,"080DF2BC normalized up axis");
    check(frame.m[8]==0 && frame.m[9]==0 && frame.m[10]==-2,"080DF2FF final cross retains raw up");
    check(frame.m[12]==3 && frame.m[13]==4 && frame.m[14]==5,"080DF31E translation copies");
    const Mat4& aligned=GameLogicCollision::getCollisionEffectTransformation(position,up,Vec3{0,1,0});
    check(aligned.m[0]==1 && aligned.m[5]==1 && aligned.m[10]==1,"080DF15A ordered alignment leaves identity");
}
// Only the two speed publications may run; every unrelated renderer slot stops.
struct SpeedInstance : geom::IParticleSystemInstance {
    std::string trace;float magnitude=0;Vec3 direction{0,0,0};
    int reserved01() const override {std::abort();}
    void reserved02() const override {std::abort();}
    void reserved03(bool) override {std::abort();}
    void reserved04() override {std::abort();}
    bool reserved05() const override {std::abort();}
    void setPaused(bool) override {std::abort();}
    bool reserved07() const override {std::abort();}
    void reserved08() override {std::abort();}
    void reserved09(bool) override {std::abort();}
    bool reserved10() const override {std::abort();}
    void reserved11(intptr_t) override {std::abort();}
    intptr_t reserved12() const override {std::abort();}
    void reserved13(intptr_t) override {std::abort();}
    void* reserved14(const void*) override {std::abort();}
    const void* reserved15() const override {std::abort();}
    void reserved16(const Vec3& value) override {direction=value;trace+='D';}
    const Vec3& reserved17() const override {std::abort();}
    void reserved18(const void*) override {std::abort();}
    void reserved19(float value) override {magnitude=value;trace+='M';}
    float reserved20() const override {std::abort();}
    void reserved21(int,int) override {std::abort();}
    void reserved22(float) override {std::abort();}
    float reserved23() const override {std::abort();}
    void reserved24(float) override {std::abort();}
    float reserved25() const override {std::abort();}
    void reserved26(float) override {std::abort();}
    float reserved27() const override {std::abort();}
    void reserved28(const Vec3&) override {std::abort();}
    const Vec3& reserved29() const override {std::abort();}
    void reserved30(float) override {std::abort();}
    float reserved31() const override {std::abort();}
    void reserved32(float) override {std::abort();}
    float reserved33() const override {std::abort();}
    int reserved34() const override {std::abort();}
    geom::IParticleSystemTemplate* getTemplate() const override {std::abort();}
    void reserved36(const Vec3&) override {std::abort();}
    void reserved37() override {std::abort();}
    float reserved38() const override {std::abort();}
    int reserved39() const override {std::abort();}
    const Vec3& getPosition() const override {std::abort();}
    void reserved41(float) override {std::abort();}
    void reserved42(bool) override {std::abort();}
    float getGasCloudRadius() const override {std::abort();}
    void setPlayer(void*) override {std::abort();}
    void* getPlayer() const override {std::abort();}
    void setMaterial(int) override {std::abort();}
    int getMaterial() const override {std::abort();}
    void setEffectController(IEffectController*) override {std::abort();}
    IEffectController* getEffectController() const override {std::abort();}
    bool getWaterSide() const override {std::abort();}
};
struct MotionBundle : EffectBundle {
    explicit MotionBundle(const EffectBundleTemplate* t):EffectBundle(t){}
    ~MotionBundle(){m_instances.clear();Object::destroy(false);}
    void setup(SpeedInstance& instance){m_speed=Vec3{3,4,0};m_hasSpeed=true;m_instances.push_back(&instance);}
    void speed(const Vec3& value){m_speed=value;m_hasSpeed=true;}
    float soundIntensity() const{return m_soundIntensity;}
};
void effectSpeedCases()
{
    Environment environment;EffectBundleTemplate settings;SpeedInstance observer;MotionBundle bundle(&settings);
    bundle.setup(observer);bundle.setSpeedForAllEffects();
    check(observer.trace=="MD","081FA22B/081FA23C magnitude precedes direction publication");
    check(bits(observer.magnitude)==bits(2.2360679774997896964f),"081FA183 fourth-root magnitude float store");
    check(bits(observer.direction.x)==bits(.6f) && bits(observer.direction.y)==bits(.8f) && observer.direction.z==0,
          "081FA266/081FA274/081FA277 normalized direction stores");
}
struct GroundQueries : ObjectManager {
    unsigned queries=0;IObject* result=nullptr;
    bool intersectLine(IObject*& hit,Vec3& point,Vec3& normal,int& material,const Vec3&,const Vec3& direction,
                       ObjectPredicator*,bool a,bool b,bool c,bool d,unsigned flags) override {
        ++queries;check(!a && !b && !c && d && flags==0,"08202BD2 ground ray query flags");
        check(direction.x==0 && direction.y<0 && direction.z==0,"08202B74 stored down direction");
        hit=result;point=Vec3{0,0,0};normal=Vec3{0,1,0};material=2;
        // A non-null hit controls the branch even though the Boolean result is false.
        return false;
    }
};
struct GroundMaterials : MaterialManager {
    unsigned lookups=0;
    void* getEffectTemplate(unsigned,unsigned material,int index) override {
        ++lookups;check(material==2 && index==0,"GroundEffectBundle ground-material retail fix");return nullptr;
    }
};
struct GroundReceiver : GroundEffectBundle {
    Vec3 position{1,1,0};Mat4 visual=Mat4::getIdentity();mutable unsigned positions=0,visuals=0;
    explicit GroundReceiver(const GroundEffectBundleTemplate* t):GroundEffectBundle(t){}
    ~GroundReceiver(){Object::destroy(false);}
    const Vec3& getAbsolutePosition() const override {++positions;return position;}
    const Mat4& getVisualAbsoluteTransformation() const override {++visuals;return visual;}
};
void groundEffectCases()
{
    Environment environment;GroundQueries queries;GroundMaterials materials;
    struct Globals {
        ObjectManager* objects=objectManager;ObjectManager* cache=Object::mObjectManager;
        IBase* oldMaterials=materialManager;
        Globals(ObjectManager& q,MaterialManager& m){objectManager=Object::mObjectManager=&q;materialManager=&m;}
        ~Globals(){objectManager=objects;Object::mObjectManager=cache;materialManager=oldMaterials;}
    } globals(queries,materials);
    GroundEffectBundleTemplate settings;settings.m_maxTriggerDistance=1.41421353816986083984375f;
    GroundReceiver ground(&settings);
    // The observer sets a real hit pointer so neither call reaches the terrain seam.
    queries.result=&ground;
    ground.calculateCurrentDistanceAndEffectPosition();
    check(queries.queries==1 && ground.positions==2 && ground.visuals==1,"08202B9E/08202C96 hit branch callback counts");
    check(materials.lookups==0,"08202CE5 live sqrt-two exceeds its rounded float radius");
    ground.position=Vec3{1,0,0};ground.calculateCurrentDistanceAndEffectPosition();
    check(materials.lookups==1,"08202CE9 ordered in-range result reaches material lookup");
}
struct PropertySettings : EffectBundleTemplate {
    mutable std::string trace;std::vector<float> values;
    Vec2 getProperty(EffectProperty property,EffectAffector affector) const override {
        check(property==EP_SoundIntensity,"081FB43B property receiver and index");
        trace+=char('0'+affector);return Vec2{0,1};
    }
    EffectPropertyScalar updateVar(float value,const Vec2& range) override {
        check(range.x==0 && range.y==1,"081FB45E copied range argument");values.push_back(value);
        return bf2x87::wide(values.size()==6?.5f:1.0f);
    }
};
void effectPropertyCases()
{
    Environment environment;
    struct HeightmapScope {
        IBase* previous=heightmapCluster;
        HeightmapScope(){heightmapCluster=nullptr;}
        ~HeightmapScope(){heightmapCluster=previous;}
    } heights;
    PropertySettings settings;
    for(unsigned a=0;a<6;++a)settings.m_property[5][a]=Vec2{0,1};
    settings.m_range[5]=Vec2{.13f,1.17f};
    MotionBundle bundle(&settings);bundle.speed(Vec3{3,4,0});bundle.updateEffectProperties();
    check(settings.trace=="034215","081FB3C1..081FB731 affector callback order");
    check(settings.values.size()==6 && settings.values[0]==5,"081FB418 speed root stored before ramp call");
    if(settings.values.size()==6)
        for(unsigned i=1;i<6;++i)check(settings.values[i]==0,"081FB4CD/081FB53C/081FB5F4/081FB6AC/081FB731 zero affector inputs");
    volatile long double product=(long double)settings.m_range[5].y-settings.m_range[5].x;
    product=product*.5L;product=product+settings.m_range[5].x;
    check(bits(bundle.soundIntensity())==bits((float)product),"081FB776 product reaches sound clamp live");
    for(unsigned a=0;a<6;++a)settings.m_property[5][a]=Vec2{0,0};
    settings.m_used[5]=1;settings.m_range[5].x=std::numeric_limits<float>::quiet_NaN();
    bundle.updateEffectProperties();
    check(std::isnan(bundle.soundIntensity()),"081FB1B4 unordered simple-range sound clamp retains NaN");
}
struct ShakeCamera : Camera {
    mutable std::string trace;Vec3 position{};
    explicit ShakeCamera(const CameraTemplate* settings):Camera(settings){}
    ~ShakeCamera(){Object::destroy(false);}
    const Vec3& getAbsolutePosition() const override {trace+='c';return position;}
};
struct ShakeVehicle : Object {
    std::string* trace;Vec3 position{1,1,0};
    ShakeVehicle(const ObjectTemplate* settings,std::string& calls):Object(settings),trace(&calls){}
    ~ShakeVehicle(){Object::destroy(false);}
    const Vec3& getAbsolutePosition() const override {*trace+='v';return position;}
};
struct ShakeQueries : ObjectManager {
    IObject* vehicle=nullptr;unsigned queries=0;
    void getObjectsFromGrid(const Vec3& center,float radius,std::vector<IObject*>& out,ObjectPredicator* predicate) override {
        check(center.x==0 && radius==7 && predicate,"081DC5DF / 081DC71E camera grid arguments");
        ++queries;out.assign(1,vehicle);
    }
};
void cameraProximityCases()
{
    using namespace retail_seam::access;
    Environment environment;ShakeQueries queries;
    struct Globals {
        ObjectManager* objects=objectManager;ObjectManager* cache=Object::mObjectManager;
        explicit Globals(ObjectManager& q){objectManager=Object::mObjectManager=&q;}
        ~Globals(){objectManager=objects;Object::mObjectManager=cache;}
    } globals(queries);
    CameraTemplate settings;ShakeCamera camera(&settings);RopeLinkTemplate objectSettings;
    ShakeVehicle vehicle(&objectSettings,camera.trace);queries.vehicle=&vehicle;
    camera.updateCloseVehicleShake();
    check(queries.queries==2 && camera.trace=="ccvccv","081DC5B0..081DC761 query and own-before-vehicle callback order");
    long double distance;const long double two=2;__asm__ volatile("fsqrt":"=t"(distance):"0"(two));
    volatile long double strength=7.L-distance;strength=strength/7.L;volatile float expected=(float)strength;
    check(bits(camera.*member(CameraShakeX{}))==bits(expected),"081DC6B3 live proximity winner");
    check(bits(camera.*member(CameraShakeY{}))==bits(expected),"081DC7E7 live force proximity winner");
    vehicle.position.x=std::numeric_limits<float>::quiet_NaN();camera.updateCloseVehicleShake();
    check(camera.*member(CameraShakeX{})==0 && camera.*member(CameraShakeY{})==0,"081DC6AD / 081DC7E5 unordered strengths refuse publication");
}
}
struct MovingTargetReceiver : TriggerableTarget {
    Mat4 transform=Mat4::getIdentity(),published=Mat4::getIdentity();Vec3 position{};unsigned publications=0;
    explicit MovingTargetReceiver(const TriggerableTargetTemplate* settings):TriggerableTarget(settings){}
    ~MovingTargetReceiver(){Object::destroy(false);}
    const Mat4& getAbsoluteTransformation() const override{return transform;}
    void setAbsoluteTransformation(const Mat4& value) override{published=value;++publications;}
    void setAbsolutePosition(const Vec3& value) override{position=value;++publications;}
};
void movingTargetCases()
{
    using namespace retail_seam::access;
    Environment environment;TriggerableTargetTemplate settings;MovingTargetReceiver target(&settings);
    target.*member(MovingTargetStart{})=Vec3{0,0,0};target.*member(MovingTargetEnd{})=Vec3{1,1,0};
    settings.m_movementType=0;target.activate();
    long double length;const long double two=2;__asm__ volatile("fsqrt":"=t"(length):"0"(two));
    volatile long double inverse=1.L/length;volatile float direction=(float)inverse;
    const Vec3 actualDirection=target.*member(MovingTargetDirection{});
    check(bits(actualDirection.x)==bits(direction) && bits(actualDirection.y)==bits(direction),"081C7AA7..081C7AB8 activation uses live norm");
    target.*member(MovingTargetState{})=3;target.*member(MovingTargetCycles{})=2;
    target.*member(MovingTargetCurrent{})=Vec3{0,0,0};target.*member(MovingTargetFinish{})=Vec3{std::numeric_limits<float>::quiet_NaN(),0,0};
    target.*member(MovingTargetDirection{})=Vec3{1,0,0};settings.m_movementSpeed=1;
    target.handleUpdate(nullptr,nullptr,1);
    check(target.position.x==1 && target.position.y==0 && target.*member(MovingTargetState{})==3,"081C7537 unordered remaining length takes the step path");
    check(target.*member(MovingTargetCycles{})==2 && target.publications==1,"081C7567 unfinished movement publishes once without deactivation");
    settings.m_movementType=1;settings.m_movementSpeed=1.17f;
    target.*member(MovingTargetCurrent{})=Vec3{359.999969f,0,0};target.*member(MovingTargetFinish{})=Vec3{2000,0,0};
    target.*member(MovingTargetDirection{})=Vec3{.13f,0,0};
    const unsigned signaling=0x7f800001;std::memcpy(&target.transform.m[12],&signaling,4);
    target.handleUpdate(nullptr,nullptr,.13f);
    volatile long double angle=(long double).13f*(long double)1.17f;angle=angle*(long double).13f;angle=angle+(long double)359.999969f;
    volatile float expectedAngle=(float)(angle-360.L);
    check(bits((target.*member(MovingTargetCurrent{})).x)==bits(expectedAngle),"081C7677 rotation wraps the live sum");
    check(bits(target.published.m[12])==0x7fc00001,"081C775D/7769 inlined matrix copy quiets translation before rotation publication");
    check(target.publications==2 && target.*member(MovingTargetState{})==3,"081C77D0 rotation publishes once and remains active");
    target.*member(MovingTargetState{})=4;target.*member(MovingTargetDelay{})=std::numeric_limits<float>::quiet_NaN();
    target.handleUpdate(nullptr,nullptr,.13f);
    check(std::isnan(target.*member(MovingTargetDelay{})) && target.*member(MovingTargetState{})==4,"081C78E5 unordered delay refuses transition");
}
UAVVehicle*& fixtureUav(UAVVehicleManager& manager)
{return (manager.*member(retail_seam::access::UavManagedVehicles{}))[0];}
struct UavReceiver : UAVVehicle {
    Vec3 position{1,2,3};mutable unsigned reads=0;unsigned writes=0;
    explicit UavReceiver(const UAVVehicleTemplate* settings):UAVVehicle(settings){}
    ~UavReceiver(){Object::destroy(false);}
    const Vec3& getAbsolutePosition() const override{++reads;return position;}
    void setAbsolutePosition(const Vec3& value) override{++writes;position=value;}
};
struct UavTemplates : ObjectTemplateManager {
    struct Control : RemoteControlledObjectTemplate {
        Control(){uavVehicleSpeed=0;uavVehicleRadius=1;uavVehicleFlightHeight=10;uavVehicleSampleResolution=1;}
    } control;
    UAVVehicleManager* manager=nullptr;UAVVehicle* replacement=nullptr;
    IObjectTemplate* getTemplate(const std::string& name) const override {
        check(name=="UAVControlObject","081CD47E control template name");fixtureUav(*manager)=replacement;
        return const_cast<Control*>(&control);
    }
};
struct UavTerrain : HeightmapCluster {
    mutable unsigned heights=0,water=0;IBase* replacement=nullptr;
    TerrainContactHeight getHeightInWorldCoords(const Vec3&) const override{
        ++heights;if(replacement)heightmapCluster=replacement;return 7;
    }
    float getWaterLevelInWorldCoords(const Vec3&) const override{++water;return 5;}
};
struct UavLogic : Logic {
    UAVVehicleManager* manager=nullptr;UAVVehicle* replacement=nullptr;
    float getExtraUAVVehicleFlightHeight() const override{fixtureUav(*manager)=replacement;return 2;}
};
void uavReceiverCases()
{
    using namespace retail_seam::access;
    Environment environment;UAVVehicleTemplate settings;UAVVehicleManager manager;
    UavReceiver entry(&settings),position(&settings),destination(&settings);
    UavTemplates templates;templates.manager=&manager;templates.replacement=&position;
    UavTerrain initial,samples;initial.replacement=&samples;
    UavLogic logic;logic.manager=&manager;logic.replacement=&destination;
    struct Globals {
        UAVVehicleManager& manager;
        ObjectTemplateManager* oldTemplates=objectTemplateManager;IBase* oldTerrain=heightmapCluster;IGameLogic* oldLogic=gameLogic;
        Globals(UAVVehicleManager& m,UavTemplates& t,UavTerrain& h,UavLogic& l):manager(m){objectTemplateManager=&t;heightmapCluster=&h;gameLogic=&l;}
        ~Globals(){fixtureUav(manager)=nullptr;objectTemplateManager=oldTemplates;heightmapCluster=oldTerrain;gameLogic=oldLogic;}
    } globals(manager,templates,initial,logic);
    fixtureUav(manager)=&entry;manager.initUAVVehicle(1);
    check(entry.*member(UavTeam{})==1 && entry.reads==0 && entry.writes==0,"081CD455 entry object receives team before template callback");
    check(position.reads==1 && position.writes==0 && position.*member(UavTurnRate{})==0 && std::signbit(position.*member(UavTurnRate{})),"081CD4E7/081CD545 vehicle reloads after template and position callbacks");
    check(initial.heights==1 && initial.water==0 && samples.water==1 && samples.heights==4,"081CD579/081CD622 terrain service reloads after callbacks");
    check(destination.writes==1 && destination.position.x==2 && destination.position.y==19 && destination.position.z==3,"081CD6CB vehicle reload follows extra-height callback");
}
struct ProjectionNode : PhysicsNode {
    Vec3 velocity{};std::string* trace=nullptr;char name='?';
    const Vec3& getPositionalSpeed() const override{*trace+=name;return velocity;}
};
struct ProjectionVehicle : PlayerControlObject {
    WorldPlayer* player=nullptr;
    explicit ProjectionVehicle(const PlayerControlObjectTemplate* settings):PlayerControlObject(settings){}
    ~ProjectionVehicle(){m_physicsNode=nullptr;Object::destroy(false);}
    void node(IPhysicsNode* value){m_physicsNode=value;}
    WorldPlayer* getOccupingPlayer() const override{return player;}
    int getTeam() override{return 0;}
};
void collisionProjectionCases()
{
    Environment environment;PlayerControlObjectTemplate settings;
    ProjectionVehicle self(&settings),other(&settings);Occupant occupant;other.player=&occupant;
    ProjectionNode selfNode,otherNode;std::string trace;
    selfNode.trace=otherNode.trace=&trace;selfNode.name='s';otherNode.name='o';
    self.node(&selfNode);other.node(&otherNode);selfNode.velocity=Vec3{2,0,0};otherNode.velocity=Vec3{1,0,0};
    WorldPlayer* player=&occupant;int team=42;
    GameLogicCollision::getAttackPlayer(&other,&self,Vec3{1,0,0},player,team);
    check(trace=="so","080DF557 / 080DF570 self speed copied before other callback");
    check(player==nullptr && team==-1,"080DF66E / 080DF674 faster self clears attribution");
    trace.clear();selfNode.velocity=Vec3{1,0,0};otherNode.velocity=Vec3{2,0,0};
    GameLogicCollision::getAttackPlayer(&other,&self,Vec3{1,0,0},player,team);
    check(player==&occupant && team==0 && trace=="so","080DF662 slower self retains occupying player and team");
    GameLogicCollision::getAttackPlayer(&other,&self,Vec3{std::numeric_limits<float>::quiet_NaN(),1,0},player,team);
    check(player==&occupant && team==0,"080DF662 unordered projection lengths retain attribution");
    trace.clear();other.player=nullptr;team=42;
    GameLogicCollision::getAttackPlayer(&other,&self,Vec3{1,0,0},player,team);
    check(player==nullptr && team==42 && trace.empty(),"080DF4D3 null occupying player clears only the player output");
    player=&occupant;
    GameLogicCollision::getAttackPlayer(nullptr,&self,Vec3{1,0,0},player,team);
    check(player==&occupant && team==42,"080DF4C4 absent PCO preserves outputs");
}
struct ReplenishProjectile : GenericProjectile {
    std::string* trace;Vec3 position{1,2,3};float amount=1;IGameLogic* replacement=nullptr;unsigned bounces=0,penetrations=0;
    ReplenishProjectile(const GenericProjectileTemplate* settings,std::string& calls):GenericProjectile(settings),trace(&calls){}
    ~ReplenishProjectile(){Object::destroy(true);}
    const Vec3& getAbsolutePosition() const override{*trace+='P';return position;}
    float getHealEffect(Vec3& contact) const override{*trace+='H';check(contact.x>1 && contact.y<2,"080DD807 stored contact passed by reference");return amount;}
    float getDamage(Vec3 contact) override{*trace+='D';check(contact.x>1 && contact.y<2,"080DDBE9 stored contact passed by value");return amount;}
    WorldPlayer* getPlayer() const override{*trace+='G';gameLogic=replacement;return nullptr;}
    bool ricochet(const Vec3& offset,const Vec3& velocity,const Vec3& normal,float fraction) override{
        *trace+='b';++bounces;check(offset.x==.13f && velocity.x==.13f && normal.y==1 && fraction==0,"080DD8C2 / 080DDC96 original ricochet arguments");return true;
    }
    bool penetrate(IObject*,const Vec3& offset,int a,int b,float fraction) override{
        *trace+='p';++penetrations;check(offset.x==.13f && a==7 && b==9 && fraction==1,"080DD906 penetration arguments");return false;
    }
};
struct ReplenishArmor : ArmorGLComp {
    std::string* trace;IObject* owner=nullptr;
    ReplenishArmor(ArmorGLCompTemplate* settings,std::string& calls):ArmorGLComp(settings),trace(&calls){}
    IObject* getObject() const override{*trace+='A';return owner;}
};
struct ReplenishLogic : Logic {
    std::string* trace=nullptr;unsigned calls=0;IObject* expected=nullptr;
    bool heal(IObject* object,float amount,WorldPlayer* player,int a,int b,float* changed,bool first,bool second) override{
        *trace+='h';++calls;check(object==expected && amount==1 && !player && a==7 && b==9 && !changed && !first && !second,"080DD962 heal call arguments");return true;
    }
    bool replenishAmmo(IObject* object,float amount,WorldPlayer* player,int a,int b,float* changed,bool first) override{
        *trace+='r';++calls;check(object==expected && amount==1 && !player && a==7 && b==9 && !changed && !first,"080DD9D0 ammo call arguments");return true;
    }
};
void replenishCollisionCases(bool resurrect)
{
    Environment environment;std::string trace;MaterialManager materials;
    struct MaterialScope{IBase* old=materialManager;explicit MaterialScope(MaterialManager& value){materialManager=&value;}~MaterialScope(){materialManager=old;}} materialScope(materials);
    // The sampler fixture's real material cache and real owned point node.
    GenericProjectileTemplate settings;settings.m_field198=materials.createMaterial("collision");
    ReplenishProjectile projectile(&settings,trace);auto* node=new PointPhysicsNode;
    node->setObject(&projectile);projectile.setComponent(IID_IPhysicsNode,node);node->release();
    SimpleObjectTemplate targetSettings;HealingTarget target(&targetSettings);target.trace=&trace;
    ArmorGLCompTemplate armorSettings;ReplenishArmor armor(&armorSettings,trace);armor.owner=&target;target.armor(&armor);
    ReplenishLogic logic,replacement;logic.trace=replacement.trace=&trace;logic.expected=replacement.expected=&target;projectile.replacement=&replacement;
    struct LogicScope{IGameLogic* old=gameLogic;explicit LogicScope(IGameLogic& value){gameLogic=&value;}~LogicScope(){gameLogic=old;}} logicScope(logic);
    const Vec3 velocity{.13f,-.37f,1.17f},normal{0,1,0},offset{.13f,-.37f,1.17f};
    if(resurrect)
    {
        projectile.amount=0;
        const bool handled=GameLogicCollision::serverHandleCollisionForResurrecter(&projectile,&target,13,17,velocity,normal,offset,7,9);
        check(!handled && projectile.bounces==1 && trace=="PDb","080DDC9C resurrection refuses while discarding true ricochet result");
        trace.clear();projectile.amount=std::numeric_limits<float>::quiet_NaN();
        check(!GameLogicCollision::serverHandleCollisionForResurrecter(&projectile,&target,13,17,velocity,normal,offset,7,9) && trace=="PDb","080DDBFE unordered damage refuses resurrection");
    }
    else
    {
        const bool healed=GameLogicCollision::serverHandleCollisionForReplenisher(true,&projectile,&target,velocity,normal,offset,7,9);
        check(healed && trace=="PHGAhp" && logic.calls==1 && replacement.calls==0,"080DD90E..080DD962 logic snapshot and player-before-armor callbacks");
        check(projectile.penetrations==1,"080DD906 handled replenishment discards false penetration result");
        trace.clear();gameLogic=&logic;
        check(GameLogicCollision::serverHandleCollisionForReplenisher(false,&projectile,&target,velocity,normal,offset,7,9) && trace=="PHGArp" && logic.calls==2,"080DD982..080DD9D0 ammo receiver and callback order");
        trace.clear();projectile.amount=0;gameLogic=&logic;
        check(GameLogicCollision::serverHandleCollisionForReplenisher(true,&projectile,&target,velocity,normal,offset,7,9) && trace=="PHb","080DD8CB refused replenishment returns true ricochet result");
    }
}
void replenisherCases(){replenishCollisionCases(false);}
void resurrecterCases(){replenishCollisionCases(true);}
struct ExitLadder : Ladder {
    mutable std::string trace;mutable Vec3 position{3,4,5};Mat4 transform=Mat4::getIdentity();bool mutatePosition=false;
    explicit ExitLadder(const LadderTemplate* settings):Ladder(settings){}
    ~ExitLadder(){Object::destroy(false);}
    const Vec3& getAbsolutePosition() const override{trace+='P';return position;}
    const Mat4& getAbsoluteTransformation() const override{trace+='T';if(mutatePosition)position={99,99,99};return transform;}
};
struct CameraLadderContainer : LadderContainer {
    Mat4 transform=Mat4::getIdentity();
    explicit CameraLadderContainer(const LadderContainerTemplate* settings):LadderContainer(settings){}
    ~CameraLadderContainer(){Object::destroy(false);}
    const Mat4& getAbsoluteTransformation() const override{return transform;}
};
void ladderCameraCases()
{
    using namespace retail_seam::access;
    Environment environment;LadderTemplate settings;ExitLadder ladder(&settings);
    ladder.*member(ExitLadderDirty{})=false;ladder.*member(ExitLadderTop{})=1;
    LadderContainerTemplate containerSettings;CameraLadderContainer container(&containerSettings);
    container.*member(CameraLadderOwner{})=&ladder;container.transform.m[13]=1;
    struct Globals {
        float margin=*ladder_detail::ladderSoldierStartGetoff;
        float scale=*ladder_detail::ladderEndCameraOffset;
        Globals(){*ladder_detail::ladderSoldierStartGetoff=2.98023223876953125e-8f;*ladder_detail::ladderEndCameraOffset=1;}
        ~Globals(){*ladder_detail::ladderSoldierStartGetoff=margin;*ladder_detail::ladderEndCameraOffset=scale;}
    } globals;
    Mat4 input=Mat4::getIdentity(),output=input;
    // 0818C0F6/0FA: 1 > (1-2^-25) is true in the live compare.
    // 0818C1B3/1B5/1B8: the COS argument is F(1-(1-2^-25))=2^-25.
    // The fixed cosine is 1-2^-51; with the identity's forward Z and zero
    // input translation, 0818C21E stores exactly 2^-51 in output Z.
    check(container.applyCameraAnimation(input,output),"0818C0FA live ladder top-band comparison");
    equal(output.m[14],4.44089209850062616169452667236328125e-16f,
          "0818C1B8 live ladder cosine argument and 0818C21E output");
    container.transform.m[13]=std::numeric_limits<float>::quiet_NaN();
    output.m[14]=-7;std::feclearexcept(FE_ALL_EXCEPT);
    check(!container.applyCameraAnimation(input,output) && output.m[14]==-7,
          "0818C0FA unordered ladder band refuses without output");
    check(!std::fetestexcept(FE_INVALID),"0818C0F6 quiet ladder band comparison");
}
void ladderExitCases()
{
    using namespace retail_seam::access;
    Environment environment;LadderTemplate settings;ExitLadder ladder(&settings);
    ladder.*member(ExitLadderDirty{})=false;ladder.*member(ExitLadderTop{})=12;ladder.*member(ExitLadderBottom{})=2;
    struct Offsets{
        float* oldTop=ladder_detail::ladderTopExitOffset;float* oldExit=ladder_detail::ladderExitOffset;
        float top=2.5f,exit=.75f;
        Offsets(){ladder_detail::ladderTopExitOffset=&top;ladder_detail::ladderExitOffset=&exit;}
        ~Offsets(){ladder_detail::ladderTopExitOffset=oldTop;ladder_detail::ladderExitOffset=oldExit;}
    } offsets;
    const Vec3 input{1,2,3};
    const Vec3 absent=LadderContainer::_getExitPosition(nullptr,input,LadderExitTop);
    check(absent.x==1 && absent.y==2 && absent.z==3 && ladder.trace.empty(),"0818C4C0 null ladder returns the raw input");
    ladder.transform.m[10]=2;ladder.mutatePosition=true;
    const Vec3 top=LadderContainer::_getExitPosition(&ladder,input,LadderExitTop);
    check(ladder.trace=="PT" && top.x==3 && top.y==13.01f && top.z==7.5f,"0818C270/0818C289 position snapshot and normalized top exit");
    ladder.trace.clear();ladder.mutatePosition=false;ladder.position={0,0,0};ladder.transform.m[10]=.99999994f;
    std::fesetround(FE_UPWARD);
    const Vec3 side=LadderContainer::_getExitPosition(&ladder,Vec3{0,0,0},LadderExitSide);
    volatile long double product=(long double).99999994f*.75L;volatile float expected=(float)-product;
    check(bits(side.z)==bits(expected),"0818C2C7 signed squared-minus-one store preserves the upward near-unit case");
    std::fesetround(FE_TONEAREST);
    const Vec3 invalid=LadderContainer::_getExitPosition(&ladder,input,static_cast<LadderExitType>(-1));
    check(invalid.x==0 && invalid.y==1.01f && invalid.z==0,"0818C330 unknown exit keeps zero before Y bias");
}
struct LandTemplate : SimpleObjectTemplate {
    std::string* trace=nullptr;bool soldier=false;
    unsigned int getClassID() const override{*trace+='C';return soldier?CID_SoldierTemplate:CID_SimpleObjectTemplate;}
    void mass(float value){m_mass=value;}
};
struct LandReceiver : Object {
    mutable unsigned positions=0;std::string* trace=nullptr;IGameLogic* replacement=nullptr;
    Vec3 first{1,2,3},second{3,4,5};
    explicit LandReceiver(const LandTemplate* settings):Object(settings){}
    ~LandReceiver(){m_armorComponent=nullptr;m_physicsNode=nullptr;Object::destroy(false);}
    void armor(IObjectComponent* value){m_armorComponent=value;}
    void node(IPhysicsNode* value){m_physicsNode=value;}
    const Vec3& getAbsolutePosition() const override{
        *trace+='P';if(++positions==2){gameLogic=replacement;return second;}return first;
    }
};
struct LandArmor : ArmorGLComp {
    std::string* trace=nullptr;float angle=std::numeric_limits<float>::quiet_NaN();
    explicit LandArmor(ArmorGLCompTemplate* settings):ArmorGLComp(settings){}
    float getAngleMod() override{*trace+='A';return angle;}
};
struct LandMaterials : MaterialManager {
    std::string* trace=nullptr;
    Material* getMaterialPtr(unsigned int material) override{*trace+='M';check(material==7,"080DDFC5 surface material lookup");return nullptr;}
    float getDamageMod(unsigned a,unsigned b) override{*trace+='D';check(a==7 && b==9,"080DE0AF damage material order");return .37f;}
};
struct LandLogic : Logic {
    std::string* trace=nullptr;IObject* expected=nullptr;unsigned calls=0;float amount=0;Vec3 position{},direction{};
    bool giveDamage(IObject* root,float damage,WorldPlayer* player,std::list<WeakPtr<WorldPlayer>>* assistants,IObject* weapon,int id,IObject* vehicle,IObject* other,
                    Vec3 point,Vec3 vector,int material,bool first,bool second,bool third) override{
        *trace+='G';++calls;amount=damage;position=point;direction=vector;
        check(root==expected && !player && !assistants && !weapon && id==-1 && !vehicle && !other && material==7 && !first && second && !third,"080DE1B4 terrain damage arguments");return true;
    }
};
void landCollisionCases()
{
    Environment environment;std::string trace;LandMaterials materials;materials.trace=&trace;
    LandTemplate settings;settings.trace=&trace;LandReceiver self(&settings);self.trace=&trace;
    ArmorGLCompTemplate armorSettings;LandArmor armor(&armorSettings);armor.trace=&trace;self.armor(&armor);
    LandLogic primary,replacement;primary.trace=replacement.trace=&trace;primary.expected=replacement.expected=&self;self.replacement=&replacement;
    struct Globals{
        IBase* oldMaterials=materialManager;IGameLogic* oldLogic=gameLogic;
        float* limit=Vars::getFloat("soldier-terrain-speed-limit",9.1f);float oldLimit=*limit;
        Globals(MaterialManager& m,IGameLogic& l){materialManager=&m;gameLogic=&l;*limit=.13f;}
        ~Globals(){materialManager=oldMaterials;gameLogic=oldLogic;*limit=oldLimit;}
    } globals(materials,primary);
    trace.clear();settings.soldier=true;const Vec3 velocity{1,1,0},normal{0,1,0},offset{.13f,-.37f,1.17f};
    GameLogicCollision::serverHandleCollisionLandOrWater(nullptr,&self,velocity,normal,offset,7,9);
    long double length;const long double two=2;__asm__ volatile("fsqrt":"=t"(length):"0"(two));
    volatile float speed=(float)length,incidence=(float)(1.L/length);
    volatile long double excess=(long double)speed-.13f;volatile float term=(float)(excess*(long double)speed);
    volatile long double product=(long double)incidence*term;product=(long double).37f*product;volatile float damage=(float)product;
    check(trace=="CMPACDPG" && primary.calls==0 && replacement.calls==1,"080DDF8E..080DE1B4 ordered queries and fresh final logic receiver");
    check(bits(replacement.amount)==bits(damage),"080DE06F unordered armor angle selects incidence before live damage association");
    check(bits(replacement.direction.x)==bits(incidence) && bits(replacement.direction.y)==bits(incidence),"080DE114 copied normalized impact direction");
    check(replacement.position.x==3.13f && replacement.position.y==3.63f && replacement.position.z==6.17f && self.positions==2,"080DDFE9 / 080DE12D independent contact-position queries");
    trace.clear();self.positions=0;gameLogic=&primary;armor.angle=.13f;
    GameLogicCollision::serverHandleCollisionLandOrWater(nullptr,&self,velocity,Vec3{std::numeric_limits<float>::quiet_NaN(),1,0},offset,7,9);
    check(std::isnan(replacement.amount) && replacement.calls==2,"080DE06F unordered incidence replaces finite armor angle");
    trace.clear();self.positions=0;gameLogic=&primary;*globals.limit=3;
    GameLogicCollision::serverHandleCollisionLandOrWater(nullptr,&self,velocity,normal,offset,7,9);
    check(trace=="C" && self.positions==0 && replacement.calls==2,"080DE1E5 stored speed below soldier threshold refuses before material query");
    trace.clear();self.positions=0;settings.soldier=false;
    GameLogicCollision::serverHandleCollisionLandOrWater(nullptr,&self,velocity,normal,offset,7,9);
    check(trace=="CMPACDPG" && replacement.calls==3,"080DE08A nonsoldier square bypasses soldier speed threshold");
}
struct ObjectImpactArmor : LandArmor {
    IObject* owner=nullptr;IGameLogic* replacement=nullptr;
    explicit ObjectImpactArmor(ArmorGLCompTemplate* settings):LandArmor(settings){}
    float getSpeedMod() override{*trace+='S';return .37f;}
    IObject* getObject() const override{*trace+='O';gameLogic=replacement;return owner;}
};
struct ObjectImpactLogic : Logic {
    std::string* trace=nullptr;IObject* target=nullptr;IObject* attacker=nullptr;bool soldier=false;
    unsigned calls=0;float amount=0;Vec3 direction{};
    bool giveDamage(IObject* object,float damage,WorldPlayer* player,std::list<WeakPtr<WorldPlayer>>* assistants,IObject* weapon,int team,IObject* launcher,IObject* vehicle,
                    Vec3 position,Vec3 normal,int material,bool first,bool second,bool third) override{
        *trace+='G';++calls;amount=damage;direction=normal;
        check(object==target && weapon==attacker && !player && !assistants && team==-1 && !launcher && !vehicle && material==9 && first && second && !third,"080DE72C / 080DED50 object-impact damage arguments");
        if(soldier)check(position.x==0 && position.y==0 && position.z==0,"080DECC3 zero soldier contact");
        else check(position.x==3.13f && position.y==3.63f && position.z==6.17f,"080DE6B9 second contact position");
        return true;
    }
};
void objectImpactCases(bool soldier)
{
    Environment environment;std::string trace;LandTemplate settings;settings.trace=&trace;
    LandReceiver self(&settings),other(&settings);self.trace=other.trace=&trace;
    ArmorGLCompTemplate armorSettings;ObjectImpactArmor armor(&armorSettings);armor.trace=&trace;armor.owner=&self;self.armor(&armor);
    LandMaterials materials;materials.trace=&trace;ObjectImpactLogic primary,replacement;
    primary.trace=replacement.trace=&trace;primary.target=replacement.target=&self;primary.attacker=replacement.attacker=&other;
    primary.soldier=replacement.soldier=soldier;self.replacement=&primary;armor.replacement=&replacement;
    struct Globals{
        IBase* oldMaterials=materialManager;IGameLogic* oldLogic=gameLogic;
        float* impact=Vars::getFloat("collision-impact-speed-limit",4);float savedImpact=*impact;
        float* limit=Vars::getFloat("soldier-impact-speed-limit",10);float savedLimit=*limit;
        int* cubic=Vars::getInt("collision-use-cubic-speedmod",0);int savedCubic=*cubic;
        int* material=Vars::getInt("collision-use-mod-on-soldier",1);int savedMaterial=*material;
        Globals(MaterialManager& m,IGameLogic& logic){materialManager=&m;gameLogic=&logic;*impact=4;*limit=3;*cubic=0;*material=1;}
        ~Globals(){materialManager=oldMaterials;gameLogic=oldLogic;*impact=savedImpact;*limit=savedLimit;*cubic=savedCubic;*material=savedMaterial;}
    } globals(materials,primary);
    trace.clear();const Vec3 velocity{3,4,0},normal{1,1,0},offset{.13f,-.37f,1.17f};
    if(soldier)GameLogicCollision::serverHandleCollisionObjectVsSoldier(&other,&self,velocity,normal,offset,7,9);
    else GameLogicCollision::serverHandleCollisionObjectVsObject(&other,&self,velocity,normal,offset,7,9);
    long double rootTwo;const long double two=2;__asm__ volatile("fsqrt":"=t"(rootTwo):"0"(two));
    volatile float vx=(float)(3.L/5.L),vy=(float)(4.L/5.L),n=(float)(1.L/rootTwo);
    volatile long double dot=(long double)vy*n;dot=dot+(long double)vx*n;
    volatile float cosine=(float)std::fabs(dot),cosineSquared=(float)((long double)cosine*cosine);
    volatile long double product=(long double).37f*cosineSquared;product=(long double).37f*product;
    volatile float damage=soldier?(float)(10.L*(long double).37f):(float)product;
    check(trace==(soldier?"MDPOG":"CCSDPPOG") && primary.calls==0 && replacement.calls==1,"080DE6C7 / 080DECED final logic reload follows armor callback");
    check(bits(replacement.amount)==bits(damage) && bits(replacement.direction.x)==bits(vx) && bits(replacement.direction.y)==bits(vy),"080DE5D0 / 080DEBDD stored damage and normalized direction");
    trace.clear();self.positions=0;gameLogic=&primary;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    if(soldier){
        *globals.limit=nan;
        GameLogicCollision::serverHandleCollisionObjectVsSoldier(&other,&self,velocity,normal,offset,7,9);
        check(trace=="MDPOG" && replacement.calls==2 && std::isnan(replacement.amount),"080DEAE4 unordered soldier limit continues damage path");
    }else{
        *globals.impact=nan;
        GameLogicCollision::serverHandleCollisionObjectVsObject(&other,&self,velocity,normal,offset,7,9);
        check(trace=="CCSDPPOG" && replacement.calls==2 && replacement.amount==0,"080DE453 unordered live excess clamps to zero");
    }
}
void objectCollisionCases(){objectImpactCases(false);}
void soldierCollisionCases(){objectImpactCases(true);}
struct ImpactMassNode : PhysicsNode {
    bool mobile=true;
    bool getIsMobile() const override{return mobile;}
};
void collisionMassCases()
{
    Environment environment;std::string trace;LandTemplate otherSettings,selfSettings;
    otherSettings.trace=selfSettings.trace=&trace;LandReceiver other(&otherSettings),self(&selfSettings);
    other.trace=self.trace=&trace;ImpactMassNode otherNode,selfNode;other.node(&otherNode);self.node(&selfNode);
    otherSettings.mass(std::numeric_limits<float>::quiet_NaN());selfSettings.mass(1);
    check(bits(getMassMod(&other,&self))==bits(.3f),"080DCCDF unordered mass ratio selects lower bound");
    otherSettings.mass(3);selfSettings.mass(-1);
    check(getMassMod(&other,&self)==1,"080DCCC4 nonpositive denominator retains default");
    selfSettings.mass(1);otherNode.mobile=false;
    check(getMassMod(&other,&self)==1,"080DCC15 immobile other bypasses ratio");
    otherNode.mobile=true;otherSettings.mass(100);selfSettings.soldier=true;
    check(getMassMod(&other,&self)==.5f,"080DCCF2 soldier mass substitutes 200");selfSettings.soldier=false;
}
struct PullRope : GrapplingHookRope {
    explicit PullRope(const GrapplingHookRopeTemplate* settings):GrapplingHookRope(settings){}
    ~PullRope(){Object::destroy(false);}
};
void ropePullCases()
{
    using namespace retail_seam::access;
    Environment environment;GrapplingHookRopeTemplate settings;PullRope rope(&settings);
    auto& particles=rope.*member(PullParticles{});particles.resize(3);
    particles[1].m_previousPosition={1,0,0};particles[2].m_previousPosition={2,0,0};
    rope.*member(PullHook{})=&particles[0];rope.*member(PullStop{})=&particles[2];
    (rope.*member(PullMethod{}))();
    check(!(rope.*member(PullPending{})),"0817A64B clears pending pull after traversal");
    for(unsigned i=1;i<3;++i)check(particles[i].m_position.x==float(i) && particles[i].m_force.x==.08f && particles[i].m_force.y==.08f && particles[i].m_force.z==0,"0817A504..0817A5F6 copied previous position and pull impulse");
    (rope.*member(PullMethod{}))();
    check(particles[1].m_force.x==.08f,"0817A3B4 cleared pending flag refuses repeat");
    rope.*member(PullPending{})=true;rope.*member(PullStop{})=&particles[0];
    (rope.*member(PullMethod{}))();
    check(!(rope.*member(PullPending{})) && particles[1].m_force.x==.08f,"0817A4E1 private stop marker skips particles but clears pending");
}
struct AttachQueries : ObjectManager {
    RopeLink* link=nullptr;RopeParticle* replacement=nullptr;unsigned calls=0;bool hits=false;
    bool intersectLine(IObject*&,Vec3&,Vec3& normal,int&,const Vec3& point,const Vec3& direction,ObjectPredicator*,bool a,bool b,bool c,bool d,unsigned flags) override{
        ++calls;check(!a && !b && !c && d && flags==0,"0817B2D5 attachment query flags");
        if(!hits && calls==1){
            check(point.x==0 && direction.x==0 && direction.z==0,"0817B1F0 first sample and zero direction");
            link->*member(retail_seam::access::AttachStart{})=replacement;
        }
        if(!hits && calls==10)check(point.x==100.1f && point.y==3 && point.z==4,"0817B210 start particle reloaded after query callback");
        normal={-1,0,0};return hits;
    }
};
void ropeAttachCases()
{
    using namespace retail_seam::access;
    Environment environment;GrapplingHookRopeTemplate settings;PullRope rope(&settings);
    RopeLinkTemplate linkSettings;auto* link=static_cast<RopeLink*>(linkSettings.createObject());
    struct LinkScope{RopeLink* value;~LinkScope(){value->destroy(false);value->release();}} linkScope{link};
    RopeParticle start,end,replacement;end.m_position={2,0,0};replacement.m_position={100,3,4};
    link->*member(AttachStart{})=&start;link->*member(AttachEnd{})=&end;
    (rope.*member(PullLinks{})).push_back(link);rope.*member(PullDirection{})=Vec3{0,0,1};
    AttachQueries queries;queries.link=link;queries.replacement=&replacement;
    struct Globals{ObjectManager* old=objectManager;ObjectManager* cache=Object::mObjectManager;
        explicit Globals(ObjectManager& q){objectManager=Object::mObjectManager=&q;}
        ~Globals(){objectManager=old;Object::mObjectManager=cache;}} globals(queries);
    std::fesetround(FE_TONEAREST);
    const auto fallback=(rope.*member(AttachMethod{}))(0);
    check(queries.calls==180 && fallback==bf2x87::wide(0),"0817B300 twenty sample times, nine misses each, creation-direction fallback");
    link->*member(AttachStart{})=&start;queries.calls=0;queries.hits=true;
    const auto angle=(rope.*member(AttachMethod{}))(0);
    const auto bytes=x87ref::candidate(x87ref::Op::Asinf,{x87ref::f32(bits(1.f)),{}}).value.bytes();
    long double arcsine=0;std::memcpy(&arcsine,bytes.data(),10);
    volatile long double expected=arcsine*(long double)57.2957763671875f;
    equal(angle,expected,"0817B3EE..0817B40E live yaw return before caller's float store");
    check(queries.calls==20,"0817B465 first hit ends each direction loop");
}
void ropeEntryCases()
{
    using namespace retail_seam::access;
    Environment environment;GrapplingHookRopeTemplate settings;PullRope rope(&settings);
    check(!rope.checkForEntry(nullptr),"0817A9D6 null player refuses before vehicle access");
    RopeLinkTemplate linkSettings;
    auto* active=static_cast<RopeLink*>(linkSettings.createObject());auto* sentinel=static_cast<RopeLink*>(linkSettings.createObject());
    struct LinkScope{RopeLink* value;~LinkScope(){value->destroy(false);value->release();}} first{active},second{sentinel};
    RopeParticle start,end;end.m_position={0,2,0};
    active->*member(AttachStart{})=&start;active->*member(AttachEnd{})=&end;active->*member(AttachDirection{})=1;
    auto& links=rope.*member(PullLinks{});links={sentinel,active,sentinel};
    check(active->getMidpoint().y==1,"081A519B..081A51EA live half-step through midpoint output store");
    check((rope.*member(EntryRunMethod{}))(links.begin()+1,-1)==1 && (rope.*member(EntryRunMethod{}))(links.begin()+1,1)==1,"0817A910 bidirectional run stops on sentinel classification");
    check((rope.*member(EntryRunMethod{}))(links.begin()+1,0)==0,"0817A907 zero direction returns zero length");
    check((rope.*member(EntryHeightMethod{}))(links.begin()+1,-1,0,.3f,1.7f)==0,"0817A975 live height inside inclusive range");
    check((rope.*member(EntryHeightMethod{}))(links.begin()+1,-1,std::numeric_limits<float>::quiet_NaN(),.3f,1.7f)==-1,"0817A981 unordered height skips to sentinel and refuses");
    check((rope.*member(EntryHeightMethod{}))(links.begin()+1,0,0,.3f,1.7f)==-1,"0817A94E zero direction refuses height search");
}
struct LaunchTemplate : BundleTemplate {void explode(){m_explodePartAtDestroy=true;}};
struct LaunchBundle : Bundle {
    std::string* trace=nullptr;Vec3 position{1,2,3};
    explicit LaunchBundle(const LaunchTemplate* settings):Bundle(settings){}
    ~LaunchBundle(){m_parent=nullptr;m_physicsNode=nullptr;m_armorComponent=nullptr;Object::destroy(false);}
    void setup(IObject* parent,IPhysicsNode* node,IObjectComponent* armor){m_parent=parent;m_physicsNode=node;m_armorComponent=armor;}
    void parent(IObject* value){m_parent=value;}
    void node(IPhysicsNode* value){m_physicsNode=value;}
    const Vec3& getAbsolutePosition() const override{*trace+='P';return position;}
    void updateFlags(unsigned set,unsigned clear) override{*trace+='F';Object::updateFlags(set,clear);}
};
struct LaunchParent : Object {
    std::string* trace=nullptr;Vec3 position{};
    explicit LaunchParent(const LaunchTemplate* settings):Object(settings){}
    ~LaunchParent(){Object::destroy(false);}
    void removeChild(IObject* child) override{*trace+='D';static_cast<LaunchBundle*>(child)->parent(nullptr);}
    float getPhysicBoundingRadius() const override{*trace+='R';return .13f;}
    const Vec3& getAbsolutePosition() const override{*trace+='Q';return position;}
};
struct LaunchArmor : ArmorGLComp {
    std::string* trace=nullptr;
    explicit LaunchArmor(ArmorGLCompTemplate* settings):ArmorGLComp(settings){}
    bool isSendingMessage() override{*trace+='S';return true;}
};
struct LaunchNode : PhysicsNode {
    std::string* trace=nullptr;LaunchBundle* owner=nullptr;IPhysicsNode* replacement=nullptr;mutable unsigned calls=0;Vec3 velocity{};
    bool getIsMobile() const override{*trace+='M';++calls;owner->node(replacement);return false;}
    void setPositionalSpeed(const Vec3& value) override{*trace+='V';++calls;velocity=value;owner->node(replacement);}
    void setRotationalSpeed(const Vec3& value) override{*trace+='W';++calls;check(value.x==0 && value.y==0 && value.z==0,"081D77C6 zero rotational launch speed");}
};
void bundleLaunchCases()
{
    Environment environment;std::string trace;LaunchTemplate settings;settings.explode();
    LaunchBundle bundle(&settings);LaunchParent parent(&settings);bundle.trace=parent.trace=&trace;
    ArmorGLCompTemplate armorSettings;LaunchArmor armor(&armorSettings);armor.trace=&trace;
    LaunchNode node,replacement;node.trace=replacement.trace=&trace;node.owner=replacement.owner=&bundle;
    node.replacement=replacement.replacement=&replacement;bundle.setup(&parent,&node,&armor);
    trace.clear();bundle.handleMessage(static_cast<TemplateMessage>(24),nullptr,false);
    check(trace=="SFDRPQMVW" && node.calls==3 && replacement.calls==0 && !bundle.getParent(),"081D777F cached node survives mobility and velocity callbacks");
    volatile float doubled=(float)((long double).13f+.13f),y=(float)((long double)doubled+2.L);
    volatile long double square=1.L+(long double)y*y;square=square+9.L;
    long double length;const long double input=square;__asm__ volatile("fsqrt":"=t"(length):"0"(input));
    volatile long double inverse=1.L/length;volatile float x=(float)inverse,dy=(float)((long double)y*inverse),z=(float)(inverse*3.L);
    check(bits(node.velocity.x)==bits((float)((long double)x*10.L)) && bits(node.velocity.y)==bits((float)((long double)dy*10.L)) && bits(node.velocity.z)==bits((float)((long double)z*10.L)),"081D76A2..081D777C launch direction stores and final scale");
}
struct ProbeContainer : LadderContainer {
    explicit ProbeContainer(const LadderContainerTemplate* settings):LadderContainer(settings){}
    ~ProbeContainer(){Object::destroy(false);}
};
struct LadderQueries : ObjectManager {
    std::string trace;std::vector<Vec3> starts,directions;unsigned hit=0;IObject* object=nullptr;bool invalidateDebug=false;
    void setOverrideLineTestLod(int value) override{trace+=value==2?'2':'-';check(value==2 || value==-1,"08189C41 / 08189F3B LOD override bounds");}
    bool intersectLine(IObject*& result,Vec3&,Vec3&,int&,const Vec3& start,const Vec3& direction,ObjectPredicator*,bool a,bool b,bool c,bool d,unsigned flags) override{
        trace+='q';starts.push_back(start);directions.push_back(direction);
        check(a && !b && !c && d && flags==0,"08189CFF..0818A0DE ladder ray flags");
        if(invalidateDebug && starts.size()==5){*ladder_detail::ladderTopExitOffset=INFINITY;std::feclearexcept(FE_ALL_EXCEPT);}
        const bool found=hit && starts.size()==hit;result=found?object:nullptr;return found;
    }
    void reset(unsigned selected=0){trace.clear();starts.clear();directions.clear();hit=selected;}
};
void ladderProbeCases()
{
    using namespace retail_seam::access;
    Environment environment;LadderTemplate settings;ExitLadder ladder(&settings);
    ladder.*member(ExitLadderDirty{})=false;ladder.*member(ExitLadderTop{})=12;ladder.*member(ExitLadderBottom{})=2;
    LadderQueries queries;queries.object=&ladder;
    struct Globals{
        ObjectManager* old=objectManager;ObjectManager* cache=Object::mObjectManager;
        float span=*ladder_detail::ladderSoldierStartGetoff,up=*ladder_detail::ladderUpRayMagSkid,offset=*ladder_detail::ladderTopExitOffset;
        int debug=*ladder_detail::ladderRayDebug;
        explicit Globals(ObjectManager& value){objectManager=Object::mObjectManager=&value;*ladder_detail::ladderSoldierStartGetoff=0;*ladder_detail::ladderUpRayMagSkid=1.7f;*ladder_detail::ladderRayDebug=0;}
        ~Globals(){objectManager=old;Object::mObjectManager=cache;*ladder_detail::ladderSoldierStartGetoff=span;*ladder_detail::ladderUpRayMagSkid=up;*ladder_detail::ladderTopExitOffset=offset;*ladder_detail::ladderRayDebug=debug;}
    } globals(queries);
    Mat4 transform=Mat4::getIdentity();
    check(ladder.checkCollision(transform,nullptr)==0 && queries.trace=="2qqqq-","08189CFF / 0818A45F / 08189F08 / 0818A3EA all four misses restore LOD");
    queries.reset(1);
    check(ladder.checkCollision(transform,nullptr)==1 && queries.trace=="2qqq-","08189D04 first down hit skips second down query");
    queries.reset(3);
    check(ladder.checkCollision(transform,nullptr)==2 && queries.trace=="2qqq-","08189F1D upper hit selects result two");
    queries.reset();ladder.trace.clear();queries.invalidateDebug=true;
    *ladder_detail::ladderSoldierStartGetoff=3;*ladder_detail::ladderRayDebug=1;transform.m[13]=11;
    check(ladder.checkCollision(transform,nullptr)==0 && queries.trace=="2qqqqq-" && ladder.trace=="PTT","0818A146 debug transform reloaded after fallback query");
    check(std::fetestexcept(FE_INVALID)!=0,"0818A15B debug scale reload observes callback infinity and zero forward lanes");
    queries.reset();queries.invalidateDebug=false;*ladder_detail::ladderRayDebug=0;*ladder_detail::ladderSoldierStartGetoff=0;
    *ladder_detail::ladderTopExitOffset=.75f;*ladder_detail::ladderUpRayMagSkid=-0x1p64f;transform.m[13]=0x1p64f;
    LadderContainerTemplate containerSettings;ProbeContainer container(&containerSettings);container.*member(ProbeClimbingUp{})=true;
    check(ladder.checkCollision(transform,&container)==0 && queries.trace=="2qq-" && queries.starts[0].y==0 && queries.directions[0].y==0,"08189E6C original (.2 + up) association cancels at extended width");
}
void ladderMountBoundaryCases()
{
    using namespace retail_seam::access;
    Environment environment;LadderTemplate settings;ExitLadder ladder(&settings);
    ladder.*member(ExitLadderDirty{})=false;ladder.*member(ExitLadderTop{})=12;ladder.*member(ExitLadderBottom{})=2;
    struct Marginal{float old=*ladder_detail::ladderBottomMarginal;Marginal(){*ladder_detail::ladderBottomMarginal=.05f;}~Marginal(){*ladder_detail::ladderBottomMarginal=old;}} marginal;
    const auto below=ladder.snapSoldierPosToLadder(Vec3{1,1,3}),above=ladder.snapSoldierPosToLadder(Vec3{1,20,3});
    const auto unordered=ladder.snapSoldierPosToLadder(Vec3{1,std::numeric_limits<float>::quiet_NaN(),3});
    check(below.x==1 && below.y==2.05f && above.y==12 && unordered.y==2.05f && unordered.z==3,"08189A34..08189A4C snap bounds and unordered lower selection");
    std::string trace;LandTemplate otherSettings;otherSettings.trace=&trace;LandReceiver other(&otherSettings);other.trace=&trace;
    LandMaterials materials;materials.trace=&trace;
    struct Materials{IBase* old=materialManager;explicit Materials(MaterialManager& value){materialManager=&value;}~Materials(){materialManager=old;}} materialScope(materials);
    trace.clear();const Vec3 zero{0,0,0};
    check(ladder.handleCollision(&other,zero,zero,zero,9,7,nullptr,nullptr) && trace=="M","08188EAF non-soldier delegates to the real SimpleObject collision body");
}
struct WindowMesh : CollisionMesh {
    std::string* trace=nullptr;LocalBoundingBox box;
    unsigned short faces[3]={0,1,2};Vec3 vertices[3]={{0,0,0},{1,0,0},{0,1,0}};
    WindowMesh():CollisionMesh(nullptr){box.m_derivedDataDirty=false;box.m_centre={.17f,.37f,1.13f};box.m_size={.1f,.1f,.1f};}
    const LocalBoundingBox* getBoundingBox(int lod) override{check(lod==2,"0817462B window bounds LOD");*trace+='B';return &box;}
    const void* getFaceVector(int lod) override{check(lod==2,"08174642 window faces LOD");*trace+='F';return faces;}
    const void* getVertexVector(int lod) override{check(lod==2,"0817465C window vertices LOD");*trace+='V';return vertices;}
};
struct LinkCollisionQueries : ObjectManager {
    RopeLink* link=nullptr;RopeParticle* replacement=nullptr;IObject* hit=nullptr;unsigned calls=0;
    bool intersectLine(IObject*& object,Vec3&,Vec3& normal,int&,const Vec3& point,const Vec3&,ObjectPredicator*,bool a,bool b,bool c,bool d,unsigned flags) override{
        ++calls;check(a && !b && !c && !d && flags==CID_SoldierTemplate,"0817981F/08179894 link query flags");
        if(calls==1)link->*member(retail_seam::access::AttachStart{})=replacement;
        if(calls==3)check(point.x==100.8f && point.y==3 && point.z==4,"0817968A start particle reloaded before next sample");
        if(calls>2)return false;
        object=hit;normal={1,0,0};return true;
    }
};
void ropeLinkCollisionCases()
{
    using namespace retail_seam::access;
    Environment environment;GrapplingHookRopeTemplate settings;
    settings.*member(LinkAttachMovement{})=0;
    settings.*member(LinkAttachTime{})=std::numeric_limits<float>::infinity();
    PullRope rope(&settings);RopeLinkTemplate linkSettings;
    auto* link=static_cast<RopeLink*>(linkSettings.createObject());
    struct LinkScope{RopeLink* value;~LinkScope(){value->destroy(false);value->release();}} linkScope{link};
    RopeParticle start,end,replacement;
    start.m_previousPosition={0,0,0};start.m_position={1,0,0};
    end.m_previousPosition={0,2,0};end.m_position={1,2,0};
    replacement.m_previousPosition={100,3,4};replacement.m_position={101,3,4};
    link->*member(AttachStart{})=&start;link->*member(AttachEnd{})=&end;
    (rope.*member(PullLinks{}))={link,link,link};
    SimpleObjectTemplate rootSettings;VehicleReceiver root(&rootSettings);
    LinkCollisionQueries queries;queries.link=link;queries.replacement=&replacement;queries.hit=&root;
    struct Globals{ObjectManager* old=objectManager;ObjectManager* cache=Object::mObjectManager;
        explicit Globals(ObjectManager& q){objectManager=Object::mObjectManager=&q;}
        ~Globals(){objectManager=old;Object::mObjectManager=cache;}} globals(queries);
    (rope.*member(PullCollisionMethod{}))();
    check(queries.calls==4,"081798A2 first clear sample stops after two probe pairs");
    check(start.m_position.x==1 && !start._byte28 && replacement._byte28 && end._byte28,"08179A42/08179994 replacement particle receives correction and rest bookkeeping");
    volatile long double t=4.0L/5.0L,sample=t+100.0L;volatile float stored=(float)sample;
    volatile long double offset=1.0L*.0001f;volatile float expected=(float)(offset+stored);
    equal(replacement.m_position.x,expected,"08179AB5 replacement offset from saved sample");
    check(!replacement.m_eventFlag && !end.m_eventFlag && !(rope.*member(PullHook{})),"08179C45 zero movement threshold prevents hook and sound path");
}
struct WindowEffect : Object {
    std::string* trace=nullptr;Mat4 transform;
    explicit WindowEffect(const IObjectTemplate* settings):Object(settings){}
    ~WindowEffect(){Object::destroy(false);}
    void setAbsoluteTransformation(const Mat4& value) override{*trace+='X';transform=value;}
    void init() override{*trace+='I';}
    void handleMessage(TemplateMessage message,WorldPlayer* player,bool value) override{
        check(int(message)==0 && !player && !value,"081749FF window effect message arguments");*trace+='M';}
};
struct WindowEffectSettings : SimpleObjectTemplate {
    WindowEffect* effect=nullptr;std::string* trace=nullptr;
    IObject* createObject() const override{*trace+='E';return effect;}
};
struct WindowReceiver : DestroyableWindow {
    std::string* trace=nullptr;bool available=true;Mat4 transform=Mat4::getIdentity();
    explicit WindowReceiver(const DestroyableWindowTemplate* settings):DestroyableWindow(settings){}
    ~WindowReceiver(){m_parent=nullptr;m_collisionMesh=nullptr;Object::destroy(false);}
    void setup(IObject* root,ICollisionMesh* mesh){
        m_parent=root;m_collisionMesh=mesh;
        object_detail::LayoutAccess::flags(this)&=~0x01000000u;
        object_detail::LayoutAccess::cachedRootParent(this)=root;
    }
    void updateFlags(unsigned set,unsigned clear) override{*trace+='U';Object::updateFlags(set,clear);}
    bool hasCollisionLod(int lod) const override{check(lod==2,"081745DC window LOD gate");*trace+='L';return available;}
    const Mat4& getAbsoluteTransformation() const override{*trace+='T';return transform;}
};
void windowEffectCases()
{
    Environment environment;std::string trace;
    WindowEffectSettings effectSettings;WindowEffect effect(&effectSettings);
    effectSettings.effect=&effect;effectSettings.trace=effect.trace=&trace;
    DestroyableWindowsBundleTemplate rootSettings;for(auto& cached:rootSettings.m_effectTemplates)cached=&effectSettings;
    VehicleReceiver root(&rootSettings);WindowMesh mesh;mesh.trace=&trace;
    DestroyableWindowTemplate settings;WindowReceiver pane(&settings);pane.trace=&trace;pane.setup(&root,&mesh);
    pane.transform.m[12]=.13f;pane.transform.m[13]=.37f;pane.transform.m[14]=-1.17f;
    pane.setIsBroken(true);
    check(pane.getIsBroken() && trace=="ULBFVTEXIM","081745CA..081749FF window callback order and final state");
    volatile long double x=(long double).17f+.13f,y=(long double).37f+.37f,z=(long double)1.13f-1.17f;
    volatile float sx=(float)x,sy=(float)y,sz=(float)z;
    equal(effect.transform.m[12],sx,"08174891 effect world X");equal(effect.transform.m[13],sy,"08174899 effect world Y");equal(effect.transform.m[14],sz,"0817489F effect world Z");
    equal(effect.transform.m[0],-1,"081748B7 local normal leaves negative X basis");equal(effect.transform.m[10],-1,"081748B7 local normal leaves negative Z basis");
    trace.clear();pane.setIsBroken(true);check(trace.empty(),"081745A5 repeated window state has no callbacks");
    pane.setIsBroken(false);check(!pane.getIsBroken() && trace=="U","08174A7A unbroken window flag update");
    trace.clear();pane.available=false;pane.setIsBroken(true);check(pane.getIsBroken() && trace=="UL","081745E4 no collision LOD skips geometry");
}
struct AnimationZiplineReceiver : Zipline {
    mutable unsigned positions=0,transforms=0;Vec3 position{0,0,0};Mat4 transform=Mat4::getIdentity();
    explicit AnimationZiplineReceiver(const ZiplineTemplate* settings):Zipline(settings){}
    ~AnimationZiplineReceiver(){Object::destroy(false);}
    const Vec3& getAbsolutePosition() const override{++positions;return position;}
    const Mat4& getAbsoluteTransformation() const override{++transforms;return transform;}
};
struct AnimationContainerReceiver : ZiplineContainer {
    mutable unsigned positions=0,transforms=0;unsigned positionWrites=0,transformWrites=0;
    Vec3 position{0,0,0};Mat4 transform=Mat4::getIdentity(),published;
    explicit AnimationContainerReceiver(const ZiplineContainerTemplate* settings):ZiplineContainer(settings){}
    ~AnimationContainerReceiver(){Object::destroy(false);}
    const Vec3& getAbsolutePosition() const override{
        if(++positions==2)const_cast<AnimationContainerReceiver*>(this)->*member(retail_seam::access::AnimationEnd{})=Vec3{0,0,0};
        return position;
    }
    void setAbsolutePosition(const Vec3& value) override{
        ++positionWrites;position=value;this->*member(retail_seam::access::AnimationEnd{})=Vec3{0,0,0};
    }
    const Mat4& getAbsoluteTransformation() const override{
        ++transforms;const_cast<AnimationContainerReceiver*>(this)->*member(retail_seam::access::AnimationMotion{})=Vec3{.13f,.37f,1.17f};return transform;
    }
    void setAbsoluteTransformation(const Mat4& value) override{++transformWrites;published=value;}
};
struct AnimationQueries : ObjectManager {
    int lod=-1;unsigned calls=0;
    void setOverrideLineTestLod(int value) override{lod=value;}
    bool intersectLine(IObject*&,Vec3&,Vec3&,int&,const Vec3&,const Vec3&,ObjectPredicator*,bool a,bool b,bool c,bool d,unsigned flags) override{
        ++calls;check(lod==2 && a && !b && !c && d && flags==0,"081D49E3 animation collision query flags and LOD");return false;
    }
};
void ziplineAnimationCases()
{
    using namespace retail_seam::access;
    Environment environment;
    struct AnimationLogic : Logic {unsigned removals=0;void removePco(IObject*) override{++removals;}} logic;
    struct LogicScope{IGameLogic* old=gameLogic;explicit LogicScope(IGameLogic& value){gameLogic=&value;}~LogicScope(){gameLogic=old;}} logicScope(logic);
    ZiplineTemplate lineSettings;AnimationZiplineReceiver line(&lineSettings);
    ZiplineContainerTemplate settings;
    for(bool stationary:{false,true})
    {
        AnimationContainerReceiver container(&settings);
        container.*member(AnimationZipline{})=&line;container.*member(AnimationStart{})=Vec3{0,0,0};
        container.*member(AnimationEnd{})=Vec3{0,0,10};
        container.*member(AnimationMotion{})=stationary?Vec3{0,0,0}:Vec3{.1f,.2f,.3f};
        const unsigned signaling=0x7f800123;std::memcpy(&container.transform.m[7],&signaling,4);
        AnimationQueries queries;
        struct Globals{ObjectManager* old=objectManager;ObjectManager* cache=Object::mObjectManager;
            explicit Globals(ObjectManager& q){objectManager=Object::mObjectManager=&q;}
            ~Globals(){objectManager=old;Object::mObjectManager=cache;}} globals(queries);
        container.updateZiplineAnimation(.1f);
        check(queries.calls==1 && queries.lod==-1 && container.positions==2 && container.transforms==1 && container.transformWrites==1,
            "081D4898 early end snapshot survives both position callbacks");
        check(container.positionWrites==unsigned(stationary),"081D4772/081D4C1F only ordered zero motion snaps to start");
        equal(container.published.m[12],.13f,"081D4ADF fresh motion after transform callback X");
        volatile long double y=(long double).37f+(stationary?-.07f:0.f);volatile float expected=(float)y;
        equal(container.published.m[13],expected,"081D4AF3 fresh motion after transform callback Y");
        equal(container.published.m[14],1.17f,"081D4AFB fresh motion after transform callback Z");
        check(bits(container.published.m[7])==(signaling|0x00400000),"081D4A88 copied matrix lane seven quieted");
    }
    check(line.positions==2 && line.transforms==2,"081D45F5/081D4603 repeated zipline dead calls retained");
}
struct EndpointQueries : ObjectManager {
    EndpointQueries* replacement=nullptr;Vec3* origin=nullptr;
    unsigned queries=0,lodCalls=0;int lod=-1;bool obstruction=false,objectHit=false;
    void setOverrideLineTestLod(int value) override{
        ++lodCalls;lod=value;if(replacement){replacement->lod=value;objectManager=replacement;}
    }
    bool intersectLine(IObject*& object,Vec3& point,Vec3&,int& part,const Vec3& start,const Vec3& direction,ObjectPredicator*,bool a,bool b,bool c,bool d,unsigned flags) override{
        ++queries;check(a && !b && !c && d,"081D1BB8/081D1C54 endpoint ray Boolean arguments");
        check(flags==(queries==1?0:CID_SoldierTemplate),"081D1C54 second endpoint ray excludes soldiers");
        check(direction.x==0 && direction.y==0 && direction.z==50,"081D1B03..081D1B09 stored endpoint direction");
        object=nullptr;part=obstruction?666:0;point={1,2,3};
        if(queries==1){check(lod==2,"081D1B52 forced collision LOD");if(origin)*origin={10,20,30};return obstruction;}
        check(lod==-1 && start.x==10 && start.y==20 && start.z==30,"081D1C54 origin reference survives earlier callback");
        return objectHit;
    }
};
struct EndpointTerrain : HeightmapCluster {
    EndpointTerrain* replacement=nullptr;mutable unsigned rays=0,waterCalls=0;float water=0;
    bool intersectRayInWorldCoords(const Vec3& from,const Vec3& to,Vec3& point,float&,Vec3&,unsigned char&,bool value) const override{
        ++rays;check(!value && from.x==10 && to.x==10 && to.y==20 && to.z==80,"081D1CF0 fallback target reloads mutated origin");
        point={1,2,3};if(replacement)heightmapCluster=replacement;return true;
    }
    float getWaterLevelInWorldCoords(const Vec3&) const override{++waterCalls;return water;}
};
void ziplineEndpointCases()
{
    Environment environment;ZiplineTemplate settings;
    struct Globals{ObjectManager* manager=objectManager;ObjectManager* cache=Object::mObjectManager;IBase* terrain=heightmapCluster;
        ~Globals(){objectManager=manager;Object::mObjectManager=cache;heightmapCluster=terrain;}} globals;
    for(unsigned scenario=0;scenario<5;++scenario)
    {
        EndpointQueries initial,active;Vec3 origin{0,0,0},target{0,0,1},endpoint{-7,-8,-9};
        initial.replacement=&active;active.origin=&origin;active.obstruction=scenario==0;active.objectHit=scenario==4;
        EndpointTerrain initialTerrain,water;initialTerrain.replacement=&water;water.water=scenario==1?3:scenario==3?std::numeric_limits<float>::quiet_NaN():1;
        objectManager=Object::mObjectManager=&initial;heightmapCluster=&initialTerrain;
        std::feclearexcept(FE_ALL_EXCEPT);
        const bool found=settings.findRopeCollisionPoint(nullptr,origin,target,endpoint,false,nullptr);
        check(initial.queries==0 && initial.lodCalls==1,"081D1B58 manager reloaded after LOD callback");
        if(scenario==0){check(!found && active.lod==2 && active.lodCalls==0 && active.queries==1 && endpoint.x==-7,"081D1BC9 part 666 refuses without restoring LOD or output");continue;}
        check(active.lod==-1 && active.lodCalls==1 && active.queries==2,"081D1BEC endpoint LOD restored before ordinary query");
        if(scenario==4){check(found && initialTerrain.rays==0 && water.waterCalls==0 && endpoint.x==1,"081D1C69 null object hit skips terrain and publishes point");continue;}
        check(initialTerrain.rays==1 && initialTerrain.waterCalls==0 && water.waterCalls==1,"081D1D51 terrain receiver reloaded after ray callback");
        check(found==(scenario!=1) && endpoint.x==(scenario==1?-7:1),"081D1D6E ordered submerged refusal preserves output");
        if(scenario==3)check(!std::fetestexcept(FE_INVALID),"081D1D6A quiet unordered water comparison continues");
    }
}
struct ObjectProbeContainer : ZiplineContainer {
    mutable Vec3 position{0,0,0};mutable Mat4 transform=Mat4::getIdentity();
    explicit ObjectProbeContainer(const ZiplineContainerTemplate* settings):ZiplineContainer(settings){}
    ~ObjectProbeContainer(){Object::destroy(false);}
    const Vec3& getAbsolutePosition() const override{return position;}
    const Mat4& getAbsoluteTransformation() const override{return transform;}
};
struct ObjectProbeQueries : ObjectManager {
    ObjectProbeContainer* container=nullptr;IObject* ignored=nullptr;unsigned calls=0,scenario=0;
    bool intersectLine(IObject*& object,Vec3&,Vec3&,int& part,const Vec3& from,const Vec3& direction,ObjectPredicator*,bool a,bool b,bool c,bool d,unsigned flags) override{
        ++calls;check(a && !b && !c && d && flags==0,"081D3E37..081D422E object probe query flags");part=0;
        if(calls<=2){check(from.x==0 && from.y==0 && from.z==0 && direction.x==(calls==1?.4f:-.4f),"081D3E37/081D3EA6 side rays keep early snapshot");container->position={100,200,300};container->transform.m[8]=17;object=nullptr;return false;}
        if(calls==3){check(direction.x==0 && direction.y==0 && direction.z==1,"081D3F3C raw forward snapshot predates side callbacks");object=scenario==1?ignored:nullptr;return scenario==1;}
        check(from.x==0 && from.y==0 && from.z==-.1f && direction.x==0 && direction.z==-.1f,"081D422E fallback retains original position and normalized axis");
        object=scenario==2?ignored:nullptr;return false;
    }
};
void ziplineObjectProbeCases()
{
    Environment environment;ZiplineTemplate ignoredSettings;AnimationZiplineReceiver ignored(&ignoredSettings);
    struct ProbeLogic : Logic {unsigned removals=0;void removePco(IObject*) override{++removals;}} logic;
    struct LogicScope{IGameLogic* old=gameLogic;explicit LogicScope(IGameLogic& value){gameLogic=&value;}~LogicScope(){gameLogic=old;}} logicScope(logic);
    ZiplineContainerTemplate settings;
    struct Globals{ObjectManager* old=objectManager;ObjectManager* cache=Object::mObjectManager;
        ~Globals(){objectManager=old;Object::mObjectManager=cache;}};
    for(unsigned scenario=0;scenario<3;++scenario)
    {
        ObjectProbeContainer container(&settings);ObjectProbeQueries queries;
        queries.container=&container;queries.ignored=&ignored;queries.scenario=scenario;
        Globals globals;
        objectManager=Object::mObjectManager=&queries;
        check(!container.CheckObjectCollision(nullptr),"081D3F63 ignored zipline or empty result refuses without soldier access");
        check(queries.calls==(scenario==1?3u:4u),"081D3F41 only a successful raw-forward ray skips fallback");
    }
    check(logic.removals==3,"object-probe controllers unregister during destruction");
}
struct PositionSearchQueries : ObjectManager {
    unsigned calls=0,grids=0,scenario=0;
    bool intersectLine(IObject*& object,Vec3&,Vec3& normal,int& part,const Vec3&,const Vec3& direction,ObjectPredicator*,bool a,bool b,bool c,bool d,unsigned flags) override{
        ++calls;check(!a && !b && c && d && flags==0,"081CF1C9..081CFDAD position search query flags");
        object=nullptr;part=0;
        if(scenario==2)return true;
        if(scenario==0 && calls==3){check(direction.x==0 && direction.y==-1 && direction.z==0,"081CF8CC first-pass floor probe");normal={0,1,0};return true;}
        return false;
    }
    void getObjectsFromGrid(const Vec3& point,float radius,std::vector<IObject*>& output,ObjectPredicator*) override{
        ++grids;check(radius==.6f && point.x==.4f && point.y==0 && point.z==0,"081CF67F/081CF9BE unlifted search candidate and grid radius");output.clear();
    }
};
void ziplinePositionSearchCases()
{
    Environment environment;ZiplineTemplate settings;AnimationZiplineReceiver line(&settings);
    struct Globals{ObjectManager* old=objectManager;ObjectManager* cache=Object::mObjectManager;
        ~Globals(){objectManager=old;Object::mObjectManager=cache;}} globals;
    for(unsigned scenario=0;scenario<3;++scenario)
    {
        PositionSearchQueries queries;queries.scenario=scenario;objectManager=Object::mObjectManager=&queries;
        const Vec3 result=line.getNewSoldierPosition({0,0,0},{7,8,9});
        if(scenario==2){check(result.x==7 && result.y==8 && result.z==9 && queries.calls==2 && !queries.grids,"081CFB61/081CF82F both shelf refusals preserve fallback");continue;}
        check(result.x==.4f && result.y==.9f && result.z==0 && queries.grids==1,"081CF70C/081CFA58 successful search adds live lift");
        check(queries.calls==(scenario==0?57u:442u),"081CF31D..081CF594 two shelves four radii 24 directions then floor-free pass");
    }
}
struct UpdateCamera : ShakeCamera {
    ZiplineContainer* owner=nullptr;mutable unsigned queries=0;
    explicit UpdateCamera(const CameraTemplate* settings):ShakeCamera(settings){}
    void* queryInterface(unsigned id) const override{
        ++queries;check(id==IID_IObject,"081D349C discarded active-camera object query");
        owner->*member(retail_seam::access::AnimationEnd{})=Vec3{0,1,0};
        return Camera::queryInterface(id);
    }
};
struct UpdateContainer : ZiplineContainer {
    ICameraObject* camera=nullptr;unsigned cameras=0;
    explicit UpdateContainer(const ZiplineContainerTemplate* settings):ZiplineContainer(settings){}
    ~UpdateContainer(){Object::destroy(false);}
    ICameraObject* getActiveCamera() override{++cameras;return camera;}
    bool isChildSoldierActive() const override{return false;}
};
void ziplineUpdateCases()
{
    using namespace retail_seam::access;
    Environment environment;
    struct NonServer : Logic {unsigned removals=0;bool isServer() const override{return false;}void removePco(IObject*) override{++removals;}} logic;
    struct LogicScope{IGameLogic* old=gameLogic;explicit LogicScope(IGameLogic& value){gameLogic=&value;}~LogicScope(){gameLogic=old;}} logicScope(logic);
    ZiplineContainerTemplate settings;UpdateContainer container(&settings);
    container.handleUpdate(.5f,4);check(container.cameras==0,"081D3447 detached update returns before base and camera");
    CameraTemplate cameraSettings;UpdateCamera camera(&cameraSettings);camera.owner=&container;container.camera=&camera;
    ZiplineTemplate lineSettings;AnimationZiplineReceiver line(&lineSettings);container.*member(AnimationZipline{})=&line;
    container.*member(UpdateRefresh{})=1;container.*member(AnimationStart{})=Vec3{0,0,0};container.*member(AnimationEnd{})=Vec3{0,0,1};
    container.*member(UpdateSlopeMotion{})=Vec3{1,2,3};
    container.handleUpdate(.5f,4);
    check(container.cameras==1 && camera.queries==1,"081D3487..081D349C update queries camera once");
    equal(container.*member(UpdateRefresh{}),1.5f,"081D34A8 no occupant still advances refresh timer");
    volatile long double product=(long double).98000002f*.5f,y=product+2.L,yy=y*y,sum=1.L+yy;sum=sum+9.L;
    const Vec3 motion=container.*member(UpdateSlopeMotion{});
    equal(motion.x,1,"081D38A4 real update accumulated X");equal(motion.y,(float)y,"081D38C1 direction reload after camera callback");equal(motion.z,3,"081D38BA real update accumulated Z");
    long double length;const long double input=sum;__asm__ volatile("fsqrt":"=t"(length):"0"(input));
    equal(container.*member(UpdateSlopeSpeed{}),(float)length,"081D38DE real update speed from live integration");
}
struct CollisionProjectile : GenericProjectile {
    std::string* trace=nullptr;Vec3 position{1,2,3};Vec3* changedVelocity=nullptr;
    unsigned previousTick=0,writes=0,types=0,bounces=0;float minimum=std::numeric_limits<float>::quiet_NaN();
    explicit CollisionProjectile(const GenericProjectileTemplate* settings):GenericProjectile(settings){}
    ~CollisionProjectile(){Object::destroy(true);}
    const Vec3& getAbsolutePosition() const override{*trace+='P';return position;}
    unsigned getPlayedImpactEffectAtTick() const override{*trace+='T';if(changedVelocity)*changedVelocity={1,0,0};return previousTick;}
    void setPlayedImpactEffectAtTick(unsigned tick) override{*trace+='I';++writes;check(tick==unsigned(WorldPref::getTickCount()),"080DD295/080DD4DA original tick published");}
    float getMinDetonationSpeed() const override{*trace+='N';return minimum;}
    int getDefaultCollisionType(int material) const override{*trace+='C';++const_cast<CollisionProjectile*>(this)->types;check(material==9,"080DCF31 collision type uses target material");return 2;}
    float getDamage(Vec3 point) override{*trace+='D';check(point.x==1.13f && point.z==4.17f,"080DCFB8 stored world contact");return .13f;}
    bool canTK() override{*trace+='K';return false;}
    Vec3 getStartPos() override{*trace+='S';return {4,5,6};}
    IObject* getLauncherVehicle() const override{*trace+='V';return nullptr;}
    IObject* getLauncherWeapon() const override{*trace+='W';return nullptr;}
    int getTeam() override{*trace+='E';return 7;}
    std::list<WeakPtr<WorldPlayer>>* getAssistPlayers() override{*trace+='F';return nullptr;}
    WorldPlayer* getPlayer() const override{*trace+='G';return nullptr;}
    bool ricochet(const Vec3&,const Vec3& value,const Vec3&,float fraction) override{
        *trace+='b';++bounces;check(value.x==1 && fraction==1,"080DD22E ricochet uses current velocity and stored complement");return false;
    }
};
struct ProjectileDamageLogic : Logic {
    std::string* trace=nullptr;IObject* target=nullptr;unsigned calls=0;float damage=0;
    bool giveDamage(IObject* object,float amount,WorldPlayer* owner,std::list<WeakPtr<WorldPlayer>>* assists,IObject* projectile,int team,IObject* weapon,IObject* vehicle,
                    Vec3 start,Vec3 direction,int material,bool first,bool canTK,bool final) override{
        *trace+='H';++calls;damage=amount;
        check(object==target && !owner && !assists && projectile && team==7 && !weapon && !vehicle && start.x==4 && direction.y<0 && material==9 && first && !canTK && !final,"080DD448 projectile damage arguments and direction snapshot");return true;
    }
};
struct ProjectileDamageArmor : ArmorGLComp {
    std::string* trace=nullptr;IObject* owner=nullptr;IGameLogic* replacement=nullptr;
    explicit ProjectileDamageArmor(ArmorGLCompTemplate* settings):ArmorGLComp(settings){}
    float getAngleMod() override{*trace+='A';return std::numeric_limits<float>::quiet_NaN();}
    IObject* getObject() const override{*trace+='O';gameLogic=replacement;return owner;}
};
void projectileCollisionCases()
{
    Environment environment;std::string trace;LandMaterials materials;materials.trace=&trace;
    ProjectileDamageLogic initial,replacement;initial.trace=replacement.trace=&trace;
    struct Globals{
        IBase* oldMaterials=materialManager;IGameLogic* oldLogic=gameLogic;
        void* oldCollision=dice::hfe::ai::CommonSingletonServer::m_iBFCollisionHandler;
        float* choke=Vars::getFloat("damage-angle-mod-choke",0);float oldChoke=*choke;
        Globals(MaterialManager& m,IGameLogic& l){materialManager=&m;gameLogic=&l;dice::hfe::ai::CommonSingletonServer::m_iBFCollisionHandler=nullptr;*choke=.13f;}
        ~Globals(){materialManager=oldMaterials;gameLogic=oldLogic;dice::hfe::ai::CommonSingletonServer::m_iBFCollisionHandler=oldCollision;*choke=oldChoke;}
    } globals(materials,initial);
    GenericProjectileTemplate settings;settings.m_field198=materials.createMaterial("projectile-collision");
    CollisionProjectile projectile(&settings);projectile.trace=&trace;
    auto* node=new PointPhysicsNode;node->setObject(&projectile);projectile.setComponent(IID_IPhysicsNode,node);node->release();
    const Vec3 normal{0,1,0},offset{.13f,-.37f,1.17f};
    for(unsigned elapsed:{0u,10u,11u,0x80000000u})
    {
        projectile.previousTick=unsigned(WorldPref::getTickCount())-elapsed;projectile.writes=projectile.types=0;trace.clear();
        const bool damaged=GameLogicCollision::serverHandleCollisionForProjectile(&projectile,nullptr,{10,.0001f,0},normal,offset,7,9,nullptr,nullptr);
        check(!damaged && projectile.types==1 && projectile.writes==unsigned(elapsed>10u),"080DCE11/080DCEFF live impact speed and unsigned ten-tick comparison");
        check(trace==(elapsed>10u?"PTNCIG":"PTNCG"),"080DD5BD unordered minimum still queries collision type");
    }
    Vec3 changed{10,.0001f,0};projectile.changedVelocity=&changed;projectile.minimum=2;projectile.previousTick=unsigned(WorldPref::getTickCount())-11u;
    projectile.types=projectile.bounces=0;trace.clear();
    check(!GameLogicCollision::serverHandleCollisionForProjectile(&projectile,nullptr,changed,normal,offset,7,9,nullptr,nullptr) && projectile.types==0 && projectile.bounces==1 && trace=="PTNIbG","080DD584 detonation speed recomputed after tick callback");
    projectile.changedVelocity=nullptr;projectile.minimum=std::numeric_limits<float>::quiet_NaN();projectile.previousTick=unsigned(WorldPref::getTickCount());
    SimpleObjectTemplate targetSettings;HealingTarget target(&targetSettings);target.trace=&trace;
    ArmorGLCompTemplate armorSettings;ProjectileDamageArmor armor(&armorSettings);armor.trace=&trace;armor.owner=&target;armor.replacement=&replacement;target.armor(&armor);
    initial.target=replacement.target=&target;trace.clear();gameLogic=&initial;
    const Vec3 velocity{.13f,-.37f,1.17f};
    check(GameLogicCollision::serverHandleCollisionForProjectile(&projectile,&target,velocity,normal,offset,7,9,nullptr,nullptr),"080DD44E successful damage retained without owner retraction");
    // LandMaterials and getDamage both emit D; their argument assertions
    // distinguish the two callbacks.
    if(trace!="PTCDADKSVWEFGOHG" || initial.calls || replacement.calls!=1)
        std::fprintf(stderr,"projectile damage trace=%s initial=%u replacement=%u\n",trace.c_str(),initial.calls,replacement.calls);
    check(trace=="PTCDADKSVWEFGOHG" && !initial.calls && replacement.calls==1,"080DD3BF..080DD448 armor object queried before game-logic receiver load");
    volatile long double xx=(long double)velocity.x*velocity.x,yy=(long double)velocity.y*velocity.y,zz=(long double)velocity.z*velocity.z,sum=yy+xx;sum=sum+zz;
    long double length;const long double input=sum;__asm__ volatile("fsqrt":"=t"(length):"0"(input));
    volatile long double inverse=1.L/length;volatile float unitY=(float)((long double)velocity.y*inverse),incidence=-unitY;
    volatile long double t=(long double)incidence+.44999999f,square=t*t,term=1.L-(1.L-square)*.13f;volatile float storedTerm=(float)term;
    volatile long double product=(long double)storedTerm*.13f;product=(long double).37f*product;
    equal(replacement.damage,(float)product,"080DD00B/080DD022 angle-term store then live damage product");
}
struct DismountQueries : ObjectManager {
    RopeLink* link=nullptr;RopeParticle* replacement=nullptr;IObject* ladder=nullptr;
    unsigned calls=0,grids=0,scenario=0;
    bool fallback() const{return scenario==1 || scenario==4;}
    float candidateX() const{return fallback()?0.f:.4f;}
    bool intersectLine(IObject*& object,Vec3&,Vec3& normal,int& part,const Vec3& from,const Vec3& direction,ObjectPredicator*,bool a,bool b,bool c,bool d,unsigned flags) override{
        ++calls;check(!a && !b && c && d && flags==0,"0817BC3E..0817CB7D dismount query flags");object=nullptr;part=0;
        if(scenario==2 || (fallback() && calls==1))return true;
        if(!fallback() && calls==2)return true;
        if(!fallback() && calls==4){normal={0,1,0};return true;}
        const unsigned first=fallback()?4:5;
        if(calls==first){
            volatile float expected=(float)((long double)candidateX()-1.L);
            check(from.x==1 && direction.x==expected && direction.y==0,"0817C13C/0817C633 first link ray uses live candidate");
            link->*member(retail_seam::access::AttachEnd{})=replacement;
        }
        if(calls==first+1)check(from.x==10 && from.y==20 && direction.x==candidateX() && direction.y==-2,"0817C18A/0817C681 fresh end particle origin with earlier direction");
        if(calls==first+2)check(from.x==candidateX() && direction.x==0 && direction.y==1.5f,"0817C211/0817C708 wire box uses fixed height");
        if(calls==first+3){volatile float expected=(float)((long double)candidateX()+.3f);check(from.x==expected,"0817C9F6 wire box uses fixed radius rather than search radius");}
        return false;
    }
    void getObjectsFromGrid(const Vec3& point,float radius,std::vector<IObject*>& output,ObjectPredicator*) override{
        ++grids;check(radius==.6f && point.x==candidateX() && point.y==0,"0817C293/0817C78A general grid query candidate");
        output.clear();if(ladder)output.push_back(ladder);
    }
    void getNoCollisionObjectsFromGrid(const Vec3&,float,std::vector<IObject*>&,ObjectPredicator*) override{retail_seam::unexpectedCallback("rope dismount reached the wrong grid query");}
};
void ropeDismountCases()
{
    using namespace retail_seam::access;
    Environment environment;
    struct Settings : GrapplingHookRopeTemplate {Settings(){m_dismountCheckOffset=.4f;m_minYNormal=.5f;}} settings;
    PullRope rope(&settings);rope.*member(DismountLift{})=.9f;
    RopeLinkTemplate linkSettings;auto* link=static_cast<RopeLink*>(linkSettings.createObject());
    struct LinkScope{RopeLink* link;~LinkScope(){link->destroy(false);link->release();}} linkScope{link};
    LadderTemplate ladderSettings;ExitLadder ladder(&ladderSettings);ladder.position={100,100,0};
    struct Globals{ObjectManager* old=objectManager;ObjectManager* cache=Object::mObjectManager;
        ~Globals(){objectManager=old;Object::mObjectManager=cache;}} globals;
    for(unsigned scenario=0;scenario<5;++scenario)
    {
        RopeParticle start,end,replacement;start.m_position={1,0,0};end.m_position={0,2,0};replacement.m_position={10,20,30};
        link->*member(AttachStart{})=&start;link->*member(AttachEnd{})=&end;
        DismountQueries queries;queries.link=link;queries.replacement=&replacement;queries.scenario=scenario;queries.ladder=scenario>=3?&ladder:nullptr;
        objectManager=Object::mObjectManager=&queries;
        const Vec3 result=(rope.*member(DismountMethod{}))({0,0,0},{7,8,9},*link);
        if(scenario==2){check(result.x==7 && result.y==8 && result.z==9 && queries.calls==2 && !queries.grids,"0817C939/0817C45C shelf refusals preserve fallback");continue;}
        check(result.x==queries.candidateX() && result.y==.9f && result.z==0 && queries.grids==1,"0817C358/0817C84F first accepted candidate uses live lift");
        check(queries.calls==(queries.fallback()?59u:60u),"0817C13C..0817CB7D selected pass and full wire ray count");
    }
    link->*member(AttachStart{})=nullptr;link->*member(AttachEnd{})=nullptr;
}
int main(int argc,char** argv)
{
    return retail_seam::runFixtureBlocks(argc,argv,"library state fixture",{
#define BLOCK(name) {#name,name}
        BLOCK(randomCases),BLOCK(soundCases),BLOCK(lightCases),BLOCK(ragdollCases),BLOCK(supplyCases),BLOCK(occupiedCases),BLOCK(depotCases),BLOCK(healingCases),BLOCK(collisionFrameCases),BLOCK(effectSpeedCases),BLOCK(groundEffectCases),BLOCK(effectPropertyCases),BLOCK(cameraProximityCases),BLOCK(movingTargetCases),BLOCK(uavReceiverCases),BLOCK(collisionProjectionCases),BLOCK(replenisherCases),BLOCK(resurrecterCases),BLOCK(ladderExitCases),BLOCK(landCollisionCases),BLOCK(objectCollisionCases),BLOCK(soldierCollisionCases),BLOCK(collisionMassCases),BLOCK(ropePullCases),BLOCK(ropeAttachCases),BLOCK(ropeEntryCases),BLOCK(bundleLaunchCases),BLOCK(ladderProbeCases),BLOCK(ladderMountBoundaryCases),BLOCK(windowEffectCases),BLOCK(ropeLinkCollisionCases),BLOCK(ziplineAnimationCases),BLOCK(ziplineEndpointCases),BLOCK(ziplineObjectProbeCases),BLOCK(ziplinePositionSearchCases),BLOCK(ziplineUpdateCases),BLOCK(projectileCollisionCases),BLOCK(ropeDismountCases),BLOCK(ladderCameraCases)
#undef BLOCK
    },checks,failures);
}
#else
int main(){return 77;}
#endif
