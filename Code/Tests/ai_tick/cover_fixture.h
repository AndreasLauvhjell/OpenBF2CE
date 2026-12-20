// [TEMP] [CHOSEN, not recovered] Complete incoming-shot cover path, with typed
// object collaborators and the observed curve boundary of cover_production.cpp.
#pragma once
#include "../../BF2/AI/AIDLL/AI/AIBotBehaviour/BBTakeCover.h"
#include "../../BF2/AI/AIDLL/AI/AIBotBehaviourPattern/BBPTakeCover.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/BFInformationEnvironment.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPICover.h"
#include "../../BF2/Math/LocalBoundingBox.h"
#include "cover_observer.h"
#include "cover_quadrant_reference.h"
namespace retail_seam { namespace ai_tick {
extern float coverCurveArgument;
extern unsigned coverCurveCalls;
}}
namespace cover_fixture {
using namespace squad_fixture_checks;
struct MobileObject : IAIObjectMobile {
    MobileObject():IAIObjectMobile(nullptr) {}
    int getId() const override { std::abort(); }
    void createInformationPlugIn(unsigned,bool) override { std::abort(); }
    void init() override { std::abort(); }
    void update() override { std::abort(); }
    const Vec3& getSpeed() override { std::abort(); }
    const Vec3& getRotationalSpeed() override { std::abort(); }
    float getSpeedMagnitude() override { std::abort(); }
    int getVehicleNumber() const override { return 0; }
    float getMaxSpeed() const override { std::abort(); }
    float getTurnRadius() const override { std::abort(); }
    float getDrag() const override { std::abort(); }
    float getCoverSearchRadius() const override { std::abort(); }
    float getLodHeight() const override { std::abort(); }
    bool isTurnable() const override { std::abort(); }
    float getSoundSphereRadius() const override { std::abort(); }
    float getSoundSphereRadiusMin() const override { std::abort(); }
    float getSoundSphereRadiusMax() const override { std::abort(); }
    float getHearingProbabilityMax() const override { std::abort(); }
    float getHearingProbabilityMin() const override { std::abort(); }
    float getAvoidCollisionLookAhead() const override { std::abort(); }
    IAIObject* getSector() const override { std::abort(); }
    int getLastPassedPortal() const override { std::abort(); }
    void positionChanged() override { std::abort(); }
    float getSprintStamina() const override { std::abort(); }
};
struct CoverObject : IAIObjectCover {
    CoverObject():IAIObjectCover(nullptr) {}
    float value=.37f;
    mutable unsigned valuesRead=0;
    int getId() const override { std::abort(); }
    void createInformationPlugIn(unsigned,bool) override { std::abort(); }
    void init() override { std::abort(); }
    void update() override { std::abort(); }
    IPlanePolygon* getObjectOutline(Mat4&) override { std::abort(); }
    // This path never reads the outline; the real IPICover stores it only.
    IPlanePolygon* getObjectOutline() override { return nullptr; }
    IPlanePolygon* getLocalObjectOutline() override { std::abort(); }
    float getCoverValue() const override { return valuesRead++%2 ? .13f : value; }
    float getHeight() const override { std::abort(); }
    float getTransparency() const override { std::abort(); }
    unsigned getPortalCount() const override { return 0; }
    unsigned getPortalVertexCount(unsigned) const override { std::abort(); }
    const Vec3& getPortalVertex(unsigned,unsigned) const override { std::abort(); }
    void getPortal(unsigned,std::vector<Vec3>&) const override { std::abort(); }
    const Vec3& getPortalCenter(unsigned) const override { std::abort(); }
    const Vec3& getPortalNormal(unsigned) const override { std::abort(); }
    float getPortalXZExtentR(unsigned) const override { std::abort(); }
    float getPortalXZExtentL(unsigned) const override { std::abort(); }
    int getPathfindingPlaneCount() const override { std::abort(); }
    const Vec3& getPathfindingPlaneCorner(int,int) const override { std::abort(); }
};
struct Object : squad_fixture_checks::Object {
    Object() { unit.equipmentType=0; }
    MobileObject mobile;CoverObject cover;
    IAIObjectMobile* getMobile() const override { return const_cast<MobileObject*>(&mobile); }
    bool isCover() const override { return true; }
    IAIObjectCover* getCover() const override { return const_cast<CoverObject*>(&cover); }
    bool isPrimary() const override { return true; }
    int getSide() const override { return 0; }
    int getFirstSecondaryObjectIterator() const override { return 0; }
    IAIObject* getSecondaryObject(int&) override { return nullptr; }
};
struct Physical : squad_fixture_checks::Physical {
    explicit Physical(Information* info):squad_fixture_checks::Physical(info) {
        bounds.m_derivedDataDirty=false;bounds.m_size={.91f,.37f,.13f};
        bounds.m_max=bounds.m_size;
    }
    LocalBoundingBox bounds;
    const LocalBoundingBox* getLocalBoundingBox() override { return &bounds; }
    float getRadius() override { return .37f; }
};
struct Mobile : IPIMobileReal {
    explicit Mobile(Information* info):IPIMobileReal(info) {m_useFirstVehicleValidPos=false;}
    unsigned getSector() const override { return ~0u; }
};
struct Environment : IAIInformationEnvironment {
    unsigned cover=~0u;
    void getFriendlyUnits(std::vector<unsigned>&,const Vec3&,ai::Bot*,float) const override { std::abort(); }
    void getFriendlyAndNeutralUnits(std::vector<unsigned>&,const Vec3&,ai::Bot*,float) const override { std::abort(); }
    // The repeated handle rates the same geometry at two distinct callback
    // values, selecting both the best-cover and lower-positive-rating paths.
    void getCover(const Bot&,std::vector<unsigned>& out) const override { out={cover,cover}; }
    float getHardware(std::vector<unsigned>&,const Vec3&,ai::Bot*) const override { std::abort(); }
    float getHardware(std::vector<unsigned>&,const Vec3&,float,int,Information*) const override { std::abort(); }
    void getEnemyObjects(std::vector<unsigned>&,ai::Bot*,float) const override { std::abort(); }
    void getObjectsWithinRadius(std::vector<unsigned>&,float,const ai::Bot&,bool,IAIInformationGridPredicate*) const override { std::abort(); }
    void getObjectsWithinRadius(std::vector<unsigned>&,const Vec3&,float,int,bool,IAIInformationGridPredicate*) const override { std::abort(); }
    void getObjectsWithinRadius(std::vector<unsigned>&,const Vec2&,float,int,bool,IAIInformationGridPredicate*) const override { std::abort(); }
    void getObjectsWithinRectangle(std::vector<unsigned>&,const Vec2&,const Vec2&,int,bool,IAIInformationGridPredicate*) const override { std::abort(); }
    void getObjectsWithinFrustum(std::vector<unsigned>&,const Frustum&,int,bool,IAIInformationGridPredicate*) const override { std::abort(); }
    void getAllInformation(std::vector<unsigned>&,int,bool,IAIInformationGridPredicate*) const override { std::abort(); }
    void getAllInformation(std::vector<unsigned>&,int,bool,IAIInformationGridPredicate*,IAIInformationGridPredicate*) override { std::abort(); }
};
struct Pathfinding : squad_fixture_checks::Pathfinding {
    mutable unsigned queries=0;
    mutable Vec3 startValue={},endValue={};
    bool findClosestValidPolygon(unsigned& polygon,unsigned& island,Vec3& result,int vehicle,
        const Vec3& start,const Vec3& end,unsigned distance,int equipment) const override {
        if(vehicle!=0 || distance!=10 || equipment!=0)std::abort();
        ++queries;startValue=start;endValue=end;polygon=0;island=0;result=start;return true;
    }
};
struct Bot : FireBot {
    explicit Bot(io::PlayerInput& input):FireBot(input) {}
    std::map<unsigned,SensedObject*> sensed;
    const std::map<unsigned,SensedObject*>& getSensedObjects() const override { return sensed; }
    bool isOrderedBehaviour(unsigned char) override { return false; }
};
__attribute__((noinline)) static Vec3 directionInstructions(const Vec3& value)
{
    // 0021F12D..0021F1FA: the corpus is outside both unit/zero skips.
    // Differences from a zero threat are already float-exact; the live square
    // and reciprocal are the values whose storage differs from the old path.
    const long double square=squareInstructions(value,{0,0,0});Vec3 result;
    __asm__ volatile("fldt %1; fsqrt; fld1; fdivp; "
        "flds 0(%2); fmul %%st(1); fstps 0(%0); "
        "flds 4(%2); fmul %%st(1); fstps 4(%0); fmuls 8(%2); fstps 8(%0)"
        ::"r"(&result),"m"(square),"r"(&value):"memory","st","st(1)");
    return result;
}
__attribute__((noinline)) static Vec3 alongInstructions(const Vec3& position,const Vec3& direction,float scale)
{
    // 0021F21C..0021F264 / 0021F286..0021F2BF: radius*scale stays live.
    volatile float radius=.37f;Vec3 result;
    __asm__ volatile("flds %3; fmuls %4; "
        "flds 0(%2); fmul %%st(1); fadds 0(%1); fstps 0(%0); "
        "flds 4(%2); fmul %%st(1); fadds 4(%1); fstps 4(%0); "
        "fmuls 8(%2); fadds 8(%1); fstps 8(%0)"
        ::"r"(&result),"r"(&position),"r"(&direction),"m"(radius),"m"(scale)
        :"memory","st","st(1)");
    return result;
}
static void run(Timer& timer,InformationManager& registry,AISettings& settings,io::PlayerInput& input)
{
    // BotNavigation::reset also queries this service during bot destruction.
    // Declare it before the bot so it outlives that reset (ELF 002EE9F7).
    Pathfinding path;IAIPathfinding::instance=&path;
    settings.setMaxNBots(2);Bot bot(input);
    auto* selfObject=new Object;auto* self=new InformationView(selfObject);
    selfObject->handle=registry.getPool()->acquire(self);bot.equipment(selfObject->handle);
    auto* physical=new Physical(self);self->setPhysical(physical);
    self->*member(retail_seam::access::InfoMobile{})=new Mobile(self);
    SCurve curve;DecleiningSlopeCurve slope;
    alignas(IPIUnit) unsigned char storage[sizeof(IPIUnit)]={};
    timer.time=std::numeric_limits<double>::infinity();
    self->setUnit(new(storage) IPIUnit(self));timer.time=0;
    auto* coverObject=new Object;auto* cover=new InformationView(coverObject);
    const unsigned handle=registry.getPool()->acquire(cover);
    cover->position={.13f,.37f,.91f};auto* coverPhysical=new Physical(cover);
    cover->setPhysical(coverPhysical);
    cover->setCover(new IPICover(cover));
    // Match the settings singleton's established placement-construction setup:
    // the interface constructor sees its already-installed instance and does
    // not ask the engine's class registry to publish a test collaborator.
    alignas(Environment) unsigned char environmentStorage[sizeof(Environment)]={};
    AISingletonServer::m_iaiInformationEnvironment=reinterpret_cast<Environment*>(environmentStorage);
    auto* environment=new(environmentStorage) Environment;environment->cover=handle;
    // Keep both objects alive until child exit: the pattern's retail destructor
    // double-deletes an array, outside the arithmetic path this fixture selects.
    auto* pattern=new BBPTakeCover(0);
    auto* behaviour=new BBTakeCover(0,0,pattern,nullptr,nullptr);
    float strengths[6]={.007f,.007f,.007f,.007f,.007f,.007f};
    auto* shot=new FireObject({0,0,0},{0,0,1},strengths,true,0,.37f);
    bot.shots.push_back({shot,1});
    unsigned different=0,differentUrgency=0,differentFactors=0;
    for(unsigned i=0;i<128;++i) {
        volatile float x=10.13f+i*.137f,y=.37f,z=.91f;
        self->position={x,y,z};
        cover->position={.13f+i*.0037f,.37f,.91f};
        volatile float coverWidth=.37f+i*.001f,coverHeight=.13f+i*.0007f;
        coverPhysical->bounds.m_size={coverWidth,coverHeight,.13f};
        coverPhysical->bounds.m_max=coverPhysical->bounds.m_size;
        // 0021EEE9..0021EF64: live squared differences, root, clamp,
        // scale, then one float argument store. Observe the actual consumer.
        volatile float minimum=10,scale=.1f;float argument;
        __asm__ volatile("flds %1; fmul %%st(0); flds %2; fmul %%st(0); faddp; "
            "flds %3; fmul %%st(0); faddp; fsqrt; flds %4; fxch; "
            "fucomi %%st(1); fcmovbe %%st(1),%%st; fstp %%st(1); fmuls %5; fstps %0"
            :"=m"(argument):"m"(y),"m"(x),"m"(z),"m"(minimum),"m"(scale):"cc","st","st(1)");
        retail_seam::ai_tick::coverCurveCalls=0;
        retail_seam::ai_tick::coverArithmeticCalls={};
        volatile float urgencyScale=.13f+i*.0037f;
        const float urgency=behaviour->calculateUrgency(&bot,true,urgencyScale);
        const Vec3 direction=directionInstructions(cover->position);
        const Vec3 start=alongInstructions(cover->position,direction,.75f);
        const Vec3 end=alongInstructions(cover->position,direction,3.f);
        equal("0021F264 production cover start X",path.startValue.x,start.x);
        equal("0021F264 production cover start Y",path.startValue.y,start.y);
        equal("0021F264 production cover start Z",path.startValue.z,start.z);
        equal("0021F2BF production cover end X",path.endValue.x,end.x);
        equal("0021F2BF production cover end Y",path.endValue.y,end.y);
        equal("0021F2BF production cover end Z",path.endValue.z,end.z);
        equal("0021EF64 production curve argument",retail_seam::ai_tick::coverCurveArgument,argument);
        equal("0021EFA3 production reaches curve",retail_seam::ai_tick::coverCurveCalls,1u);
        const auto& calls=retail_seam::ai_tick::coverArithmeticCalls;
        int expectedFirst,expectedSecond;
        cover_reference::quadrants(self->position,shot->getOrigin(),true,expectedFirst,expectedSecond);
        equal("0021E4CB production quadrant call",calls.quadrants,1u);
        equal("0021E4EF production threat-minus-self axis",calls.first,expectedFirst);
        equal("0021E56B production diagonal",calls.second,expectedSecond);
        equal("0021F402 production dimension calls",calls.factors,2u);
        equal("0021F4BD production denominator calls",calls.denominators,2u);
        equal("0021F56A production multiplier calls",calls.multipliers,1u);
        volatile float w=.2f,h=.5f,wh=.25f,hh=.75f,width=.91f,height=.37f;float factor;
        // Both positive scaled ratios are below one in this corpus. Division,
        // scaling and weighting stay live until the sole 0021F402 store.
        __asm__ volatile("flds %1; fdivs %2; fmuls %3; fmuls %4; "
            "flds %5; fdivs %6; fmuls %7; fmuls %8; faddp; fstps %0"
            :"=m"(factor):"m"(coverHeight),"m"(height),"m"(h),"m"(hh),
                "m"(coverWidth),"m"(width),"m"(w),"m"(wh):"st","st(1)");
        equal("0021F402 production dimension factor",calls.factor,factor);
        volatile float oldW=coverWidth/width,oldH=coverHeight/height;
        oldW=oldW*.2f;oldH=oldH*.5f;
        volatile float oldWeightedW=oldW*.25f,oldWeightedH=oldH*.75f,oldFactor=oldWeightedW+oldWeightedH;
        differentFactors+=oldFactor!=factor;
        const long double square=squareInstructions(self->position,cover->position);float denominator;
        __asm__ volatile("fldt %1; fsqrt; fmuls %2; fstps %0"
            :"=m"(denominator):"m"(square),"m"(factor):"st");
        equal("0021F4BD production denominator",calls.denominator,denominator);
        float multiplier;volatile float gain=.3f,one=1;
        __asm__ volatile("flds %2; fdivs %3; fmuls %4; fadds %5; fmuls %1; fstps %0"
            :"=m"(multiplier):"m"(calls.previous),"m"(calls.rating),"m"(calls.best),"m"(gain),"m"(one):"st");
        equal("0021F56A production cover multiplier",calls.multiplier,multiplier);
        volatile float fire=.007f,hundred=100,threshold=.19f;
        float total,scaled,expectedUrgency;
        __asm__ volatile("flds %2; fmuls %3; fstps %0; flds %0; fmuls %4; fstps %1"
            :"=&m"(total),"=m"(scaled):"m"(fire),"m"(multiplier),"m"(hundred):"st");
        equal("0036E802 selected slope table index",static_cast<int>(scaled),1);
        // ELF 0036E201..0036E207 copies 004A33B4 (3CEF8D24) into
        // slope table entry one. SCurve returns exact one for this distance.
        volatile float slopeValue=.0292421058f,oneFactor=1;
        __asm__ volatile("fld1; fmuls %1; fsubs %2; fmuls %3; fmuls %4; fstps %0"
            :"=m"(expectedUrgency):"m"(slopeValue),"m"(threshold),"m"(oneFactor),"m"(urgencyScale):"st");
        equal("0021EFC3 production final urgency",urgency,expectedUrgency);
        volatile float oldDifference=slopeValue-threshold,oldUrgency=oldDifference*urgencyScale;
        differentUrgency+=oldUrgency!=expectedUrgency;
        volatile float xx=x*x,yy=y*y,zz=z*z,sum=xx+yy+zz;
        volatile float oldRoot=std::sqrt(sum),oldArgument=oldRoot*.1f;
        different+=oldArgument!=argument;
    }
    equal("0021EF64 corpus distinguishes float intermediates",different>0,true);
    equal("0021EFC3 corpus distinguishes early urgency store",differentUrgency>0,true);
    equal("0021F402 corpus distinguishes intermediate dimension stores",differentFactors>0,true);
    equal("0021F342 each evaluation queries two covers",path.queries,256u);
    // Select the other real quadrant call site as well: an occupied sensed
    // primary with no secondary seats, in the same initialized registry.
    bot.shots.clear();
    auto* targetObject=new Object;targetObject->unit.hasOccupation=true;
    targetObject->unit.occupied=true;
    auto* target=new InformationView(targetObject);
    targetObject->handle=registry.getPool()->acquire(target);
    target->position={0,0,0};target->setPhysical(new Physical(target));
    alignas(IPIUnit) unsigned char targetStorage[sizeof(IPIUnit)]={};
    timer.time=std::numeric_limits<double>::infinity();
    target->setUnit(new(targetStorage) IPIUnit(target));timer.time=0;
    bot.sensed.emplace(targetObject->handle,nullptr); // This body reads only the map key.
    for(volatile float x:{.13f,-.37f,.91f}) {
        self->position={x,.37f,.91f};
        retail_seam::ai_tick::coverArithmeticCalls={};
        behaviour->calculateUrgency(&bot,true,.37f);
        int first,second;
        cover_reference::quadrants(self->position,target->position,false,first,second);
        const auto& calls=retail_seam::ai_tick::coverArithmeticCalls;
        equal("0021F891 production sensed quadrant call",calls.quadrants,1u);
        equal("0021F8BB production sensed arm",calls.fire,false);
        equal("0021F8D0 production sensed axis",calls.first,first);
        equal("0021F96C production sensed diagonal",calls.second,second);
    }
}
static void squadOrder(Timer& timer,InformationManager& registry,AISettings& settings)
{
    SCurve curve;
    Pathfinding path;IAIPathfinding::instance=&path;
    Game game;CommonSingletonServer::m_iaiGame=&game;
    settings.setMaxNBots(-1);
    auto* bots=new BotManager;IBotManager::instance=bots;
    auto* coordinator=new SquadCoordinator(0,0);
    Player player;Players players;players.entries[0]=&player;
    CommonSingletonServer::m_iaiPlayerFactory=&players;
    auto* squadEntry=new SquadMember(coordinator,&player,0,0,0);
    squadEntry->m_request->m_handle=~0u;coordinator->m_squadMembers.push_back(squadEntry);
    struct ManagerObject : Object {
        InformationManager* after=nullptr;unsigned calls=0;
        unsigned getInformation(int) override { ++calls;informationManager=after;return handle; }
    } object;
    auto* info=new InformationView(&object);
    object.handle=registry.getPool()->acquire(info);player.vehicle=&object;
    info->setPhysical(new Physical(info));
    info->*member(retail_seam::access::InfoMobile{})=new Mobile(info);
    object.unit.strengths[0]=100;
    alignas(IPIUnit) unsigned char unitStorage[sizeof(IPIUnit)]={};
    timer.time=std::numeric_limits<double>::infinity();
    auto* unit=new(unitStorage) IPIUnit(info);info->setUnit(unit);timer.time=0;
    InformationManager replacement;object.after=&replacement;
    struct Target : StrategicFixture {
        CoordinateScalar gravity(const Vec3&,int) override { return 1; }
        Vec3 getOrderPos(int vehicle,int side) const override {
            if(vehicle!=0 || side!=1)std::abort();return {.13f,.37f,.91f};
        }
    } target;
    AIStrategicObjectManager objects;objects.addStrategicObject(&target);
    struct Area : AIStrategicArea {
        Area():AIStrategicArea("fixture",0u,1.f) {}
        Vec3 getOrderPos(int vehicle,int side) const override {
            if(vehicle!=0 || side!=1)std::abort();return {.91f,.13f,.37f};
        }
    } area;
    struct Water : Pathfinding {
        bool getMaterial(const Vec3&,int vehicle,int equipment,unsigned char& result) const override {
            if(vehicle!=0 || equipment!=0)std::abort();result=4;return true;
        }
    } water;
    IAIPathfinding::instance=&water;
    informationManager=&registry;
    const int expectedStrength=static_cast<int>(unit->getStrategicStrengths()[0]+.5f);
    equal("001A807A production captured strength manager",
        coordinator->getStrategicStrength(static_cast<StrategicStrengthType>(0)),expectedStrength);
    equal("001A8095 vehicle callback replaced global",informationManager==&replacement,true);
    informationManager=&registry;Vec3 position={};
    equal("001A7C4F production captured nearest-area manager",coordinator->getValidSaPos(squadEntry,position),true);
    equal("001A7CF9 nearest-area position",position.z,.91f);
    equal("001A7C6A vehicle callback replaced global",informationManager==&replacement,true);
    informationManager=&registry;
    equal("001A7DA2 production captured explicit-area manager",coordinator->getValidSaPos(squadEntry,&area,position),true);
    equal("001A7E40 explicit-area position",position.x,.91f);
    equal("001A7DBD vehicle callback replaced global",informationManager==&replacement,true);
    informationManager=&registry;
    equal("001A4DF9 production captured water-query manager",coordinator->isPosOnWater(squadEntry,position),true);
    equal("001A4E09 vehicle callback replaced global",informationManager==&replacement,true);
    equal("squad manager-order callbacks",object.calls,4u);
    informationManager=&registry;
}
static void formationForward(InformationManager& registry,AISettings& settings)
{
    Game game;game.members=1;CommonSingletonServer::m_iaiGame=&game;
    settings.setMaxNBots(-1);auto* bots=new BotManager;IBotManager::instance=bots;
    auto* coordinator=new SquadCoordinator(0,0);
    Player player;Players players;players.entries[0]=&player;
    CommonSingletonServer::m_iaiPlayerFactory=&players;
    auto* squadEntry=new SquadMember(coordinator,&player,0,0,0);
    squadEntry->m_request->m_handle=~0u;coordinator->m_squadMembers.push_back(squadEntry);
    Object object;auto* info=new InformationView(&object);
    object.handle=registry.getPool()->acquire(info);player.vehicle=&object;
    auto* mobile=new plane_fixture::Mobile;
    info->*member(retail_seam::access::InfoMobile{})=mobile;
    auto* formation=coordinator->m_formation;
    formation->m_slots[0]->hasSquadMemberAssigned=true;formation->m_slots[0]->m_memberIndex=0;
    unsigned different=0;
    for(unsigned i=0;i<129;++i) {
        volatile float x=i==128 ? std::numeric_limits<float>::max() : .13f+i*.00137f;
        volatile float z=i==128 ? std::numeric_limits<float>::max() : .91f;
        mobile->velocity={x,.37f,z};Vec2 expected;
        // ELF 001AB57D..001AB60E: live square/root/reciprocal; DE F1
        // computes ST1=ST0/ST1, so the pushed one divides by the root.
        __asm__ volatile("flds %2; fmul %%st; flds %1; fmul %%st; faddp; fsqrt; "
            "fld1; .byte 0xde,0xf1; flds %2; fmul %%st(1); fstps 4(%0); "
            "fmuls %1; fstps 0(%0)"
            ::"r"(&expected),"m"(x),"m"(z):"memory","st","st(1)");
        formation->updateFormationForwardVector();
        equal("001AB60B production forward Z",formation->m_forward.y,expected.y);
        equal("001AB60E production forward X",formation->m_forward.x,expected.x);
        volatile float xx=x*x,zz=z*z,sum=xx+zz,inverse=1.f/std::sqrt(sum),oldX=x*inverse,oldZ=z*inverse;
        different+=oldX!=expected.x || oldZ!=expected.y;
    }
    equal("001AB601 corpus distinguishes early normalization stores",different>0,true);
    formation->m_forward={.13f,.37f};
    mobile->velocity={std::numeric_limits<float>::quiet_NaN(),0,0};
    formation->updateFormationForwardVector();
    equal("001AB554 unordered speed retains forward X",formation->m_forward.x,.13f);
    equal("001AB554 unordered speed retains forward Z",formation->m_forward.y,.37f);
}
}
