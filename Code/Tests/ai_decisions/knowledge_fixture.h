// [TEMP] [CHOSEN, not recovered] Owned knowledge collaborators; unused calls abort.
#pragma once
#include "../ai_tick/plane_fixture.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/InformationKnown.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIPhysicalDummy.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIPhysicalKnown.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIPhysicalReal.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIUnit.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/IPIArmament.h"
#include "../../BF2/AI/AIDLL/AI/AIKnowledge/WeaponInfo.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/WeaponInfoManager.h"
#include "../../BF2/AI/AIDLL/AI/AIBotActionPlan/BAPWrapperWeapon.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/SCurve.h"
#include "../../BF2/AI/AIDLL/AI/AIUtils/CurveArithmetic.h"
#include "../../BF2/AI/AIDLL/AI/AIStrategicEntity/AreaAssignment.h"
#include "../../BF2/AI/AIDLL/AI/AIStrategic/SAI.h"
#include "../../BF2/AI/AIDLL/AI/AIPathFinding/NavMesh/MapProperties.h"
#include "../../BF2/AI/AIDLL/AI/Main/AILODManager.h"
#include "../../BF2/AI/AIDLL/AI/Main/IBotManager.h"
namespace retail_seam { namespace access {
RETAIL_MEMBER(KnowledgeTime,Information,double,m_time)
RETAIL_MEMBER(KnowledgeInterval,Information,float,m_allowedTimeDiff)
RETAIL_MEMBER(Assigned,AreaAssignment,float*,m_assigned)
RETAIL_MEMBER(TargetCount,AreaAssignment,int*,m_targetCount)
RETAIL_MEMBER(Calculated,AreaAssignment,bool,m_calculated)
RETAIL_MEMBER(UnitAmmo,IPIUnit,float,m_ammo)
RETAIL_MEMBER(UnitAmmoTime,IPIUnit,double,m_ammoTime)
RETAIL_MEMBER(UnitModifier,IPIUnit,float,m_strengthMod)
RETAIL_MEMBER(WrappedFloat,BAPWrapperWeapon,BAPVariable<float>*,m_float)
RETAIL_MEMBER(WrappedInteger,BAPWrapperWeapon,BAPVariable<int>*,m_integer)
} }
namespace knowledge_fixture {
struct Weapon : WeaponInfo {
    explicit Weapon(int count):WeaponInfo(nullptr),ammo(count) {}
    int ammo;float heat=.37f;std::function<void()> onRead;
    int getShotsInMag(int magazine) override { require(magazine==0);if(onRead)onRead();return ammo; }
    int getAmmo() const override { return ammo; }
    int getCurrentAmmo() const override { std::abort(); }
    int getNumberOfMags() const override { std::abort(); }
    bool isReadyToFire() const override { std::abort(); }
    double getTimeOfFiring() const override { std::abort(); }
    float getHeat() const override { if(onRead)onRead();return heat; }
    bool usesHeat() const override { std::abort(); }
    CoordinateScalar getSecurity() const override { std::abort(); }
    CoordinateScalar getSecurity(double) const override { std::abort(); }
};
struct Armament : IPIArmament {
    explicit Armament(Information* info):IPIArmament(info) {}
    unsigned reads=0;using IPIArmament::m_weapons;
    unsigned getWeapon(int) override { std::abort(); }
    std::vector<unsigned>& getWeapons() override { ++reads;return m_weapons; }
    void updateWeapons() override { std::abort(); }
};
struct Physical : IAIObjectPhysical {
    Physical():IAIObjectPhysical(nullptr) {}
    float health=.371f, maximum=1; mutable unsigned reads=0;
    int getId() const override { std::abort(); }
    void createInformationPlugIn(unsigned int,bool) override { std::abort(); }
    void init() override { std::abort(); } void update() override { std::abort(); }
    float getHealth() override { ++reads;return health; }
    float getMaxHealth() const override { ++reads;return maximum; }
    float getMass() const override { std::abort(); }
    float getVolume() const override { std::abort(); }
    float getArmour(const Vec3&) const override { std::abort(); }
    float getBestArmour() const override { std::abort(); }
    const LocalBoundingBox* getLocalBoundingBox() const override { std::abort(); }
    BoundingBox* getCurrentBoundingBox() override { std::abort(); }
    BoundingBox* getBoundingBox(const Mat4&) override { std::abort(); }
    float getRadius() const override { return .31f; }
    Vec3 getSphereLocalOffset() const override { std::abort(); }
    float getSmallestRadius() const override { std::abort(); }
    float getSubSpheres2d(std::vector<Vec2>&) const override { std::abort(); }
    int getStrType() const override { std::abort(); }
    bool isTouchingTerrain(Vec3& out) const override { out={.1f,.2f,.3f};return true; }
    bool isInAir() const override { return false; }
    bool isInWater() const override { return true; }
    int getMaterial() const override { std::abort(); }
    float getManDownTimeLeft() const override { std::abort(); }
    float getMaxManDownTime() const override { std::abort(); }
    bool getManDown() const override { return true; }
    bool doesAffectPathfinding() const override { std::abort(); }
    int getMapPosId() const override { std::abort(); }
    bool enablePhysics(int) override { std::abort(); }
    bool disablePhysics(int) override { std::abort(); }
    bool hasPhysicsEnabled() override { std::abort(); }
};
struct Unit : IAIObjectUnit {
    Unit():IAIObjectUnit(nullptr) { for(int& n:strengths) n=16777219; }
    int strengths[64];
    int getId() const override { std::abort(); }
    void createInformationPlugIn(unsigned int,bool) override { std::abort(); }
    void init() override { std::abort(); } void update() override { std::abort(); }
    int getAmmo() const override { std::abort(); }
    int getMaxAmmo() const override { return 100; }
    const int* getBattleStrengths() const override { return strengths; }
    const int* getStrategicStrengths() const override { return strengths; }
    int getBattleStrength(int) const override { std::abort(); }
    int getStrategicStrength(int) const override { std::abort(); }
    void setBattleStrength(int,int) override { std::abort(); }
    void setStrategicStrength(int,int) override { std::abort(); }
    int getEquipmentType() const override { std::abort(); }
    bool useNoPathfindingToGetToObject() const override { std::abort(); }
    bool hasExposedSoldier() const override { std::abort(); }
    bool getAlwaysTargetSoldier() const override { std::abort(); }
    bool isOccupied() const override { std::abort(); }
    float getCullDistance() const override { std::abort(); }
    float getCullDistanceSqr() const override { std::abort(); }
    float getEntryRadius() const override { std::abort(); }
    IAIObject* getOccupier() const override { std::abort(); }
    IAIObject* getOccupiedObject() const override { std::abort(); }
    double getLastPlayerPossesionTime() const override { std::abort(); }
    void setLastPlayerPossesionTime(double) override { std::abort(); }
    int getTeamLock() const override { std::abort(); }
    bool mustBorrowArmament(IAIObject*) const override { return false; }
    int getOccupyingPlayerId() const override { std::abort(); }
    io::PlayerInputMap getSelectKey() const override { std::abort(); }
    void setMissileLockStatus(int) override { std::abort(); }
    int getMissileLockStatus() const override { std::abort(); }
    const Vec3& getEntryPositionOfNonMobile() const override { std::abort(); }
};
struct Object : plane_fixture::Object {
    Physical physical; Unit unit; unsigned primaries=0;
    Vec3 position={.1f,.2f,.3f}; Mat4 transform={{1,0,0,0,0,1,0,0,0,0,1,0,.1f,.2f,.3f,1}};
    IAIObjectPhysical* getPhysical() const override { return const_cast<Physical*>(&physical); }
    IAIObjectUnit* getUnit() const override { return const_cast<Unit*>(&unit); }
    int getSide() const override { return 1; }
    const Vec3& getPosition() const override { return position; }
    const Mat4& getTransformation() const override { return transform; }
    bool isPrimary() const override { ++const_cast<Object*>(this)->primaries;return false; }
};
struct Dummy : IPIPhysicalDummy {
    explicit Dummy(Information* info):IPIPhysicalDummy(info,0,nullptr,nullptr,.31f,0,0,0,0,0,false,0) {}
    float getManDownTimeLeft() const override { std::abort(); }
    float getMaxManDownTime() const override { std::abort(); }
    bool getManDown() const override { return false; }
};
struct ClockPhysical : IPIPhysicalKnown {
    explicit ClockPhysical(Information* info):IPIPhysicalKnown(info) {}
    unsigned calls=0;double time=0;
    void setTime(double value) override { ++calls;time=value; }
    float getHealth() const override { return .371f; }
};
static float expectedModifier(float x,const float* table)
{
    // ELF 0036F558..0036F5A5 then 002F0950..002F0956, with a fixture table.
    const float hundred=100,one=1,half=.5f; float rounded;int index;long double live;
    __asm__ volatile("flds %2; fmuls %3; fsts %0; fstpt %1"
        :"=m"(rounded),"=m"(live):"m"(x),"m"(hundred):"st");
    __asm__ volatile("cvttss2si %1,%0":"=r"(index):"m"(rounded));
    const float integer=static_cast<float>(index);float result;
    __asm__ volatile("fldt %1; fsubs %2; flds %3; fsub %%st(1); "
        "fxch %%st(1); fmuls %4; fxch %%st(1); fmuls %5; faddp; fmuls %6; fadds %6; fstps %0"
        :"=m"(result):"m"(live),"m"(integer),"m"(one),"m"(table[index+1]),"m"(table[index]),"m"(half):"st","st(1)");
    return result;
}
static void run(unsigned block,Timer& timer,AISettings& settings)
{
    using namespace retail_seam::access;
    Object object; InformationReal info(&object,0,0,0,0);
    float table[102];for(unsigned i=0;i<102;++i) table[i]=static_cast<float>(i*i+3)/10003;
    SCurve::curveValues=table;
    if(block<3) {
        IPIPhysical* physical=block==0 ? static_cast<IPIPhysical*>(new Dummy(&info))
            : block==1 ? static_cast<IPIPhysical*>(new IPIPhysicalKnown(&info))
                       : static_cast<IPIPhysical*>(new IPIPhysicalReal(&info));
        physical->setTime(.1);
        // Real::getMod refreshes the plug-in once more before returning its stored modifier.
        require(physical->getMod()==expectedModifier(object.physical.health,table));
        require(object.physical.reads>=2);
        object.physical.maximum=std::numeric_limits<float>::quiet_NaN();
        const unsigned reads=object.physical.reads;
        physical->setTime(.2); require(physical->getMod()==expectedModifier(0,table));
        require(object.physical.reads>reads);
        if(block==1) require(physical->getManDown() && physical->isInWater());
    } else if(block==3) {
        InformationKnown known(&object,0,0,1,0,0,1);
        known.*member(KnowledgeTime{})=9007199254740992.0;
        known.*member(KnowledgeInterval{})=-.5f;
        require(known.setTime(9007199254740992.0)); // ELF 002DBA29 retains the half unit.
        require(object.primaries==2 && known.getTimeStamp()==9007199254740992.0);
        require(!known.setTime(std::numeric_limits<double>::quiet_NaN()));
    } else if(block==4 || block==5) {
        auto* physical=new ClockPhysical(&info); info.setPhysical(physical);
        if(block==4) require(info.setTime(.1)); else info.setTimeOnPlugIns(.1);
        require(physical->calls==1 && physical->time==.1);
        require(physical->time!=static_cast<float>(physical->time));
    } else if(block==6 || block==7) {
        AreaAssignment area(4);float strength[4]={.13f,.37f,.71f,.91f};
        float count[4]={.37f,-.37f,std::numeric_limits<float>::quiet_NaN(),2147483648.0f};
        area.*member(Calculated{})=true;
        float* answer;
        if(block==6) answer=area.setVecToMatch(strength,count);
        else { EnemyStatistics enemy(4);for(unsigned i=0;i<4;++i) {enemy.m_strength[i]=strength[i];enemy.m_count[i]=count[i];}
            answer=area.setVecToMatch(&enemy); }
        for(unsigned i=0;i<4;++i) { int expected;
            __asm__ volatile("cvttss2si %1,%0":"=r"(expected):"m"(count[i]));
            require(answer[i]==strength[i] && (area.*member(TargetCount{}))[i]==expected);
            require((area.*member(Assigned{}))[i]==0); }
        require(!(area.*member(Calculated{})));
    } else if(block==8) {
        // ELF 003C011D stores first, even when both broadcasts have no recipient.
        IBotManager::instance=nullptr; AILODManager::m_instance=nullptr;
        settings.setViewDistance(.37f);require(settings.getViewDistance()==.37f);
        settings.setViewDistance(std::numeric_limits<float>::quiet_NaN());
        require(std::isnan(settings.getViewDistance()));
    } else if(block==9) {
        MapProperties map; map.setMaxSlope(.37f);
        // ELF 002FE14A consumes the float argument and stores the engine cosine result.
        require(map.m_maxSlopeCos==.9323273301124573f);
        require(map.m_maxSlopeCos!=1);
    } else if(block>=10 && block<=12) {
        auto* physical=new ClockPhysical(&info);info.setPhysical(physical);
        // Match the existing placement-construction fixture's initialized backing storage.
        // A future clock value forces the constructor's pre-cache-initialization refresh.
        alignas(IPIUnit) unsigned char storage[sizeof(IPIUnit)]={};
        timer.now=std::numeric_limits<double>::infinity();
        IPIUnit* unit=new(storage) IPIUnit(&info);
        unit->*member(UnitAmmo{})=.37f;unit->*member(UnitAmmoTime{})=0;
        if(block==10) {
            require(unit->calculateStrMod(.371f));
            const float value=unit->*member(UnitModifier{});
            require(!unit->calculateStrMod(.371f) && value==unit->*member(UnitModifier{}));
            require(value>.25f && value<1);
        } else if(block==11) {
            require(unit->getAmmo(.1)==1); // no armament: leave the cached ammo untouched.
            require(unit->getAmmo(.1)==.37f && unit->*member(UnitAmmoTime{})==.1);
            require(unit->getAmmo(.1)!=static_cast<double>(.37));
            WeaponInfoManager weapons;WeaponInfoManager::m_instance=&weapons;
            Weapon first(16777219),second(3);
            auto* armament=new Armament(&info);info.setArmament(armament);
            armament->m_weapons={~0u,weapons.registerInformation(&first),0,weapons.registerInformation(&second)};
            float converted,convertedSecond,total=0,expected;long double live;const float maximum=100;
            // ELF 002F1757..002F17DD: CVTSI2SS inputs, every sum stores, quotient stores last.
            __asm__ volatile("cvtsi2ss %1,%%xmm0; movss %%xmm0,%0":"=m"(converted):"m"(first.ammo):"xmm0");
            __asm__ volatile("cvtsi2ss %1,%%xmm0; movss %%xmm0,%0":"=m"(convertedSecond):"m"(second.ammo):"xmm0");
            __asm__ volatile("flds %1; fadds %0; fstps %0; flds %2; fadds %0; fstps %0"
                :"+m"(total):"m"(converted),"m"(convertedSecond):"st");
            __asm__ volatile("flds %3; fdivrs %2; fsts %0; fstpt %1"
                :"=m"(expected),"=m"(live):"m"(total),"m"(maximum):"st");
            require(unit->getAmmo(.2)==expected && armament->reads==6);
            require(live!=expected && static_cast<float>((static_cast<long double>(first.ammo)+second.ammo)/100)!=expected);
            second.ammo=-1;require(unit->getAmmo(.3)==1 && unit->getAmmo(.3)==expected);
        } else {
            unit->*member(UnitModifier{})=.37f;unit->calculateStrengths();
            float converted,expected;const int integer=16777219;const float factor=.37f;
            // ELF 002F160E..002F1637 converts the signed integer to float BEFORE multiplying.
            __asm__ volatile("cvtsi2ss %2,%%xmm0; movss %%xmm0,%0; flds %0; fmuls %3; fstps %1"
                :"=m"(converted),"=m"(expected):"m"(integer),"m"(factor):"xmm0","st");
            require(static_cast<double>(converted)!=integer && unit->getBattleStrengths()[0]==expected);
            unit->setTime(.1);require(unit->*member(UnitAmmoTime{})==.1);
        }
    } else if(block==13 || block==14) {
        Weapon weapon(23);BAPVariable<WeaponInfo*> source(nullptr,&weapon);bool success=false,finished=false;
        if(block==13) {
            BAPVariable<float> first(nullptr,-1),second(nullptr,-2);
            BAPWrapperWeapon wrapper(static_cast<BAPWrapperWeapon::ValueId>(1),&first,&source,false);
            weapon.onRead=[&] { wrapper.*member(WrappedFloat{})=&second; };
            require(wrapper.execute(nullptr,success,finished));
            require(first.m_value==.37f && second.m_value==-2 && success && finished);
        } else {
            BAPVariable<int> first(nullptr,-1),second(nullptr,-2);
            BAPWrapperWeapon wrapper(static_cast<BAPWrapperWeapon::ValueId>(0),&first,&source,true);
            weapon.onRead=[&] { wrapper.*member(WrappedInteger{})=&second; };
            require(wrapper.execute(nullptr,success,finished));
            require(first.m_value==23 && second.m_value==-2 && success && !finished);
        }
    } else std::abort();
    std::printf("AI knowledge fixture block %u: assertions passed\n",block);std::fflush(stdout);
}
}
