// [TEMP] [CHOSEN, not recovered] Independent, content-free real-object blocks.
#include "active_object_state.h"
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "exit_game_query.h"
#include "callback_boundaries.h"
#include "normal_random.h"
#include "system_clock.h"
#include "../x87_reference/library_policy_oracle.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Game/Objects/Base/Camera.h"
#include "../../BF2/Game/Objects/CameraTemplate.h"
#include "../../BF2/Game/Objects/Game/ObjectSpawner.h"
#include "../../BF2/Game/Objects/ObjectSpawnerTemplate.h"
#include "../../BF2/Game/Objects/GameLogicComp/ArmorGLCompTemplate.h"
#include "../../BF2/Game/Objects/GameLogicComp/DamageEffects.h"
#include "../../BF2/Game/Objects/TemplateLeaves.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include "../../BF2/Scene/Object/PlayerManager.h"
#include "../../BF2/Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../BF2/Animation/BoneAnimation/Skeleton.h"
#include "../../BF2/Core/System.h"
#include "../../BF2/Game/Objects/EngineTemplate.h"
#include "../../BF2/Game/Objects/Game/KitTemplate.h"
#include <cmath>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <csignal>
#include <cfenv>
#include <cstring>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>
using namespace dice::hfe;
using namespace dice::hfe::world;
using namespace retail_seam;
namespace dice { namespace hfe { namespace world { extern ResponsePhysicsManager* responsePhysicsManager; } } }
namespace {
unsigned checks;
void require(bool value,const char* name){++checks;if(!value){std::fprintf(stderr,"%s failed\n",name);std::abort();}}
struct Logic : CoolingLogicBoundary {bool isServer() const override{return true;}int getGameStatus() override{return 1;}};
struct ResponseScope {ResponsePhysicsManager value;ResponsePhysicsManager* old=responsePhysicsManager;
    ResponseScope(){responsePhysicsManager=&value;}~ResponseScope(){responsePhysicsManager=old;}};
struct Clock : System {
    double now=1.0000000000000002;
    double getExactTime() override{return now;}
    double getWallClockTime() override{return now;}
};
struct ClockScope {
    Clock value;System* old=g_system;
    ClockScope(){setSystemClock((1ULL<<52)+1,1ULL<<52);g_system=&value;}~ClockScope(){g_system=old;}
};
struct Environment {
    ClockScope clock;PhysicsNodeFixture physics;ResponseScope responses;EffectBundleTemplate anchorTemplate;
    EffectBundleFixture anchor{&anchorTemplate};ExitGameQuery query;Logic logic;
    IGame* oldGame=game;IGameLogic* oldLogic=gameLogic;
    PlayerManager players;PlayerManager* oldPlayers=playerManager;
    Environment(){game=&query;gameLogic=&logic;playerManager=&players;}
    ~Environment(){game=oldGame;gameLogic=oldLogic;playerManager=oldPlayers;}
};
template<class Base>struct ObjectReplay:Base {
    template<class T>explicit ObjectReplay(const T* t):Base(t){}
    ~ObjectReplay(){Object::destroy(false);}
};
void depot(){
    Environment e;SupplyDepotTemplate t;t.m_initialAmmo={.1f};t.m_maxAmmo={10};t.m_ammoRegeneration={.3f};
    t.m_ammoRate={10};t.m_inverseAmmoRate={.1f};t.m_workOnSoldiers=false;t.m_workOnVehicles=false;
    ObjectReplay<SupplyDepot> object(&t);object.update(.1f);
    // 081BA79A/79C/79E: live .1 + .1*.3 before stock store.
    const float expected=static_cast<float>(static_cast<long double>(.1f)+static_cast<long double>(.1f)*.3f);
    require(active::ammo(object)[0]==expected,"081BA79E real depot stock");
    require(active::ammoToGive(object)[0]==1,"081BA826 real depot count");
    object.reloadAmmo(nullptr);
}
void trigger(){
    Environment e;TriggerableTemplate t;ObjectReplay<Triggerable> object(&t);
    require(!object.checkTriggerableArea(),"081C52A9 empty player area");require(!object.isOccupied(),"081C552C empty occupancy");
    require(object.handleTrigger(.1f),"081C5862 empty target list");
}
void target(){
    Environment e;TriggerableTargetTemplate t;TriggerableTemplate tt;t.m_movementType=0;t.m_movementSpeed=.3f;
    ObjectReplay<TriggerableTarget> object(&t);ObjectReplay<Triggerable> trigger(&tt);
    active::motion(object,3,0,{.1f,0,0},{10,0,0},{1,0,0});object.handleUpdate(&object,&trigger,.1f);
    const float step=static_cast<float>(static_cast<long double>(.1f)*.3f);
    const float expected=static_cast<float>(static_cast<long double>(.1f)+step);
    require(active::state(object)==3&&active::current(object).x==expected,"081C75D5 real target movement");
    active::motion(object,4,NAN,{0,0,0},{0,0,0},{0,0,0});object.handleUpdate(&object,&trigger,.1f);
    require(active::state(object)==4&&std::isnan(active::delay(object)),"081C78E5 unordered delay");
}
void spawner(){
    Environment e;
    // Client construction avoids the server's template lookup; the tested
    // spawn refusal still executes the dedicated spawnObject body.
    e.query.server=false;ObjectSpawnerTemplate t;ObjectReplay<ObjectSpawner> object(&t);
    require(object.spawnObject()==-1,"0818F0F8 empty spawn template");object.snapSpawnedObject(nullptr);
    require(!object.getHasUseButton(),"0818FEF8 zero use radius");
}
void camera(){
    Environment e;CameraTemplate t;ObjectReplay<Camera> object(&t);
    object.m_viewMode=0;object.m_soldierShakeX=1;object.m_soldierShakeY=2;object.updateCloseVehicleShake();
    require(object.m_soldierShakeX==0&&object.m_soldierShakeY==0,"081DC55F view gate resets shake");
}
void effect(){
    Environment e;EffectBundleTemplate t;ObjectReplay<EffectBundle> object(&t);bool override=true;
    require(!object.getIsFirstPerson(&override)&&!override,"081FA5F6 no local player");
    object.setSpeedForAllEffects();object.updateEffectProperties();
}
void armor(){
    Environment e;ArmorGLCompTemplate t;ArmorGLComp armor(&t);
    // 082173E0 refuses before any access to the absent owner.
    armor.playEffect();require(!armor.getEffect(0),"08219F35 absent damage map");
    t.setWaterDamageDelay(.1f);t.setDeepWaterDamageDelay(.3f);
    active::water(armor,false,false,9,9);armor.UpdateWaterDamage(.1f);
    require(active::shallowTimer(armor)==.1f&&active::deepTimer(armor)==.3f,"0821B762/0821B6A2 water timer reset");
}
void random(){
    const unsigned before=Rand.m_seed;setNormalRandomCache(true,.1f);require(Rand.getNormal()==.1f,"08166D84 cached normal");
    bool valid;float cached;normalRandomCache(valid,cached);require(!valid&&cached==.1f,"08166D8A consumes cache");
    require(Rand.m_seed==before,"08166D91 cached seed unchanged");
    setNormalRandomCache(true,NAN);require(std::isnan(Rand.getNormal()),"08166D84 cached NaN");
}
void player(){
    Environment e;Player object(-1,nullptr);
    active::blur(object,0,.1f,.3f);active::tickBlur(object,.03f);
    // 080F71F2..080F7207: subtract, keep the register, divide, then store.
    const long double left=static_cast<long double>(.1f)-.03f;
    require(active::blurValue(object)==static_cast<float>(left/.3f),"080F7207 real player blur");
    active::visionStamp(object,1e-8f);active::tickVision(object,.1f);
    require(active::visionStamp(object)==1e-8f,"080F7766 real unrounded clock gate");
}
void skeleton(){
    using dice::anim::Skeleton;
    struct Rig {
        Skeleton value;Skeleton::Bone bones[5];Skeleton::BoneTemplate templates[5];Mat4 transforms[5];
        Rig(){value.m_bones=bones;value.m_boneTemplates=templates;value.m_transforms=transforms;value.m_boneCount=5;
            for(int i=0;i<5;++i){transforms[i]=Mat4::getIdentity();transforms[i].m[12]=static_cast<float>(i);}}
        ~Rig(){value.m_bones=nullptr;value.m_boneTemplates=nullptr;value.m_transforms=nullptr;}
    } rig;
    rig.value.executeAnimations();require(rig.value.m_pendingStages.empty(),"0834E794 real empty animation queue");
    Skeleton::IkHandle handle;handle.m_boneIndex=3;handle.m_effectorBoneIndex=3;
    handle.m_target={1,.3f,.1f};handle.m_transform=Mat4::getIdentity();handle.m_transform.m[12]=.1f;
    require(rig.value.applyIkSolver(handle)==3,"0834CB4E real IK effector index");
    require(rig.transforms[3].m[12]==.1f&&rig.transforms[3].m[13]==0,"0834CAD3 real IK effector matrix");
}
void engineSound(){
    struct TemplateReplay:EngineTemplate {using EngineTemplate::m_engineSound;};
    Environment e;TemplateReplay t;ObjectReplay<EngineBase> engine(&t);float rpm=.3f;
    t.m_engineSound.m_swayTimeFirst=-1;t.m_engineSound.m_swayTimeLast=-1;
    {
        t.m_engineSound.m_byte00=0;EngineSound sound(&t,&engine,&engine,&t.m_engineSound,&rpm);
        sound.update(false,.1f,0);
        require(active::soundValue(sound,0)==.25f&&active::soundValue(sound,1)==.25f,"083F1C46 real legacy evaluators");
    }
    {
        t.m_engineSound.m_byte00=1;EngineSound sound(&t,&engine,&engine,&t.m_engineSound,&rpm);
        sound.update(false,.1f,0);
        require(active::soundLoad(sound)==0&&active::noiseCountdown(sound)==-1,"083F206B stopped engine countdown");
        const unsigned seed=Rand.m_seed;sound.update(true,.1f,0);
        require(Rand.m_seed!=seed&&std::isfinite(active::soundValue(sound,0)),"083F2249 real engine noise refresh");
    }
    for(float input:{NAN,INFINITY,-INFINITY}) {
        t.m_engineSound.m_byte00=1;EngineSound sound(&t,&engine,&engine,&t.m_engineSound,&rpm);
        sound.update(false,input,0);
        require(std::isnan(active::soundLoad(sound)),"083F1B7E real stopped engine multiplies input by zero");
    }
}
void swayClock(){
    std::fesetround(FE_TONEAREST);
    struct TemplateReplay:EngineTemplate {using EngineTemplate::m_engineSound;};
    System clock;Environment e;g_system=&clock;
    TemplateReplay t;ObjectReplay<EngineBase> engine(&t);float rpm=0;
    t.m_engineSound.m_swayTimeFirst=t.m_engineSound.m_swayTimeLast=1;
    t.m_engineSound.m_swayAmplitudeFirst=t.m_engineSound.m_swayAmplitudeLast=1;
    t.m_engineSound.m_swayFrequencyFirst=t.m_engineSound.m_swayFrequencyLast=1;
    active::gear(engine,1);
    // 083D2483/24A0 store integer conversions to binary64; FDIVP at
    // 083D24A9 returns live, and 083F2421 stores directly to binary32.
    // The +1 denominator puts the exact quotient below the midpoint;
    // the -1 denominator puts it above. A binary64 return erases that side.
    for(long long offset:{-1LL,1LL}) {
        const unsigned long long denominator=(1ULL<<39)+offset;
        const unsigned long long numerator=denominator+(1ULL<<15);
        setSystemClock(numerator,denominator);
        EngineSound sound(&t,&engine,&engine,&t.m_engineSound,&rpm);
        long double quotient;float time,phase;const float scale=.85000002f;
        const double n=static_cast<double>(numerator),d=static_cast<double>(denominator);
        asm volatile("fldl %3; fdivl %4; fstpt %0; fldt %0; fstps %1;"
                     "flds %1; fmuls %5; fstps %2"
            : "=&m"(quotient),"=&m"(time),"=&m"(phase)
            : "m"(n),"m"(d),"m"(scale):"st");
        const long double expected=library_policy_oracle::extended(x87ref::Op::ScalarSin,phase);
        const auto result=sound.updateSwayEffect(true);
        require(static_cast<long double>(result)==expected,"083F2421 production sway single clock rounding");
    }
}
void kitRate(){
    // 081863A5..081863C1: the shipped JBE reaches abort on unordered too.
    for(float rate:{NAN,INFINITY,-INFINITY,0.0f,.1f,.2f,FLT_MIN}) {
#if defined(__i386__) || defined(__x86_64__)
        unsigned char aborts;const float bound=.2f;
        asm volatile("flds %1; flds %2; fucomip %%st(1),%%st; fstp %%st(0); setbe %0"
            : "=qm"(aborts) : "m"(rate),"m"(bound) : "st","st(1)","cc");
#else
        const bool aborts=std::isnan(rate)||rate>=.2f;
#endif
        const pid_t child=fork();require(child>=0,"kit rate fork");
        if(!child) {
            const rlimit noCore={0,0};setrlimit(RLIMIT_CORE,&noCore);
            KitTemplate kit;kit.setAbilityRestoreRate(rate);_exit(0);
        }
        int status;require(waitpid(child,&status,0)==child,"kit rate wait");
        require(aborts?(WIFSIGNALED(status)&&WTERMSIG(status)==SIGABRT):(WIFEXITED(status)&&WEXITSTATUS(status)==0),
            "081863A7 real kit rate abort branch");
    }
}
}
int main(int argc,char** argv){
    void(*blocks[])()={depot,trigger,target,spawner,camera,effect,armor,random,player,skeleton,engineSound,kitRate,swayClock};
    if(argc==3&&std::strcmp(argv[1],"--block")==0) {
        char* end=nullptr;const unsigned long index=std::strtoul(argv[2],&end,10);
        if(!*argv[2]||*end||index>=sizeof(blocks)/sizeof(*blocks))return 2;
        blocks[index]();std::printf("active object fixture block %lu: %u checks passed\n",index,checks);return 0;
    }
    if(argc!=1)return 2;
    for(unsigned i=0;i<sizeof(blocks)/sizeof(*blocks);++i){std::fflush(nullptr);const pid_t child=fork();if(child<0)return 2;
        if(!child){blocks[i]();std::printf("active object fixture block %u: %u checks passed\n",i,checks);std::fflush(nullptr);_exit(0);}
        int status;if(waitpid(child,&status,0)!=child||!WIFEXITED(status)||WEXITSTATUS(status)){
            std::fprintf(stderr,"active object fixture block %u failed, wait status=%d\n",i,status);return 1;}
    }return 0;
}
