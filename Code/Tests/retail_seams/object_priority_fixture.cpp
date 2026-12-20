// [TEMP] [CHOSEN, not recovered] Real relevance scoring with an independent
// instruction-width reference. No network manager, sockets or content is used.
#include "fixture_blocks.h"
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "refill_player_boundary.h"
#include "exit_game_query.h"
#include "../../BF2/Core/System.h"
#include "../../BF2/Core/SettingsRepostitory.h"
#include "../../BF2/Game/Common/ServerConnection.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Game/Objects/Networkables/Networkables.h"
#include "../../BF2/Game/Objects/Object.h"
#include "../../BF2/Game/Objects/ObjectLayoutAccess.h"
#include "../../BF2/IO/Network/NetworkManager.h"
#include "../../BF2/Physics/PhysicsNode.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include "../../BF2/Core/ClassManager.h"
#include "../../BF2/Scene/Object/ObjectManager.h"
#include "../../BF2/Scene/Object/BinTreeCuller.h"
#include "../../BF2/Scene/Object/QuadTreeCuller.h"
#include "../../BF2/Game/Objects/GameLogicComp/ArmorGLComp.h"
#include "../../BF2/Game/Objects/GameLogicComp/ArmorGLCompTemplate.h"
#include "member_access.h"
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

using namespace dice::hfe;
using namespace dice::hfe::world;
namespace dice { namespace hfe { extern ClassManager* classManager;
namespace world { extern ResponsePhysicsManager* responsePhysicsManager; } } }
namespace retail_seam { namespace access {
RETAIL_MEMBER(RepairPoints,ArmorGLCompTemplate,std::vector<RepairPoint>,m_repairPoints)
} }
namespace {
unsigned checks,failures;
void check(bool ok,const char* name) {
    ++checks; if(!ok) { ++failures; std::fprintf(stderr,"FAIL %s\n",name); }
}
unsigned bits(float x) { unsigned result; std::memcpy(&result,&x,4); return result; }
struct PlayerReceiver : RefillPlayerBoundary { int getId() const override { return 7; } };
struct ObjectReceiver : Object {
    Vec3 position{0,0,0};
    explicit ObjectReceiver(const IObjectTemplate* t):Object(t) {}
    ~ObjectReceiver() { object_detail::LayoutAccess::physicsNode(this)=nullptr; Object::destroy(false); }
    const Vec3& getAbsolutePosition() const override { return position; }
    void* queryInterface(unsigned int) const override { return nullptr; }
};
struct SpeedReceiver : PhysicsNode {
    Vec3 speed{0,0,0};
    const Vec3& getPositionalSpeed() const override { return speed; }
};
struct Logic : retail_seam::CoolingLogicBoundary { bool isServer() const override { return true; } };
struct ResponseScope {
    ResponsePhysicsManager responses;
    ResponsePhysicsManager* old=responsePhysicsManager;
    ResponseScope() { responsePhysicsManager=&responses; }
    ~ResponseScope() { responsePhysicsManager=old; }
};
struct Environment {
    retail_seam::PhysicsNodeFixture physics;
    ResponseScope responses;
    EffectBundleTemplate t;
    retail_seam::EffectBundleFixture anchor{&t};
    retail_seam::ExitGameQuery query;
    Logic logic;
    IGame* oldGame=game; IGameLogic* oldLogic=gameLogic;
    Environment() { game=&query;gameLogic=&logic; }
    ~Environment() { game=oldGame;gameLogic=oldLogic; }
};
long double root(long double x) {
    long double out;
#if defined(__i386__) || defined(__x86_64__)
    asm volatile("fldt %1; fsqrt; fstpt %0" : "=m"(out) : "m"(x) : "st","cc");
#else
    out=std::sqrt(x);
#endif
    return out;
}
// 0808901E..9063: live Z^2+(Y^2+X^2) range gate.
// 08089071..9096: live differences, (Y^2+X^2)+Z^2 root; copies to float
// do not replace the differences on the x87 stack. 080890FB alone stores
// falloff. The cone consumes live scaled float delta lanes, then stores.
// 080891A9..91BA sums stored cone/falloff with live capped speed. The raw
// return stores there; the scaled return spills before queryInterface at
// 080891DC and has one final store after bonus and base-priority multiplication.
float reference(Vec3 p,const Mat4& view,Vec3 v,float range,float square,float threshold,bool raw,float base) {
    volatile long double gx=(long double)view.m[12]-p.x,gy=(long double)view.m[13]-p.y,gz=(long double)view.m[14]-p.z;
    volatile long double xx=gx*gx,yy=gy*gy,zz=gz*gz,yxGate=yy+xx,norm=zz+yxGate;
    if(!((long double)square>=norm))return 0;
    volatile long double dx=(long double)p.x-view.m[12],dy=(long double)p.y-view.m[13],dz=(long double)p.z-view.m[14];
    volatile float sx=(float)dx,sy=(float)dy,sz=(float)dz;
    xx=dx*dx;yy=dy*dy;zz=dz*dz;
    volatile long double yx=yy+xx;norm=yx+zz;
    volatile long double distance=root(norm);
    if((long double)FLT_EPSILON>distance)distance=.001f;
    volatile long double inv=1.0L/distance,nx=(long double)sx*inv,ny=(long double)sy*inv,nz=(long double)sz*inv;
    volatile long double quotient=distance/(long double)range;
    volatile float falloff=(float)(1.0L-quotient);
    volatile long double px=nx*view.m[8],py=ny*view.m[9],pz=nz*view.m[10],first=py+px,dot=first+pz;
    volatile float cone=dot>=(long double)threshold ? 1 : 0;
    if(10.0L>distance)cone=1;
    xx=(long double)v.x*v.x;yy=(long double)v.y*v.y;zz=(long double)v.z*v.z;
    first=xx+yy;norm=first+zz;
    volatile long double speed=norm/1600.0L,capped=1.0L>speed ? speed : 1.0L;
    volatile long double cf=(long double)cone+falloff,priority=cf+capped;
    if(raw)return (float)priority;
    volatile float spilled=(float)priority;
    volatile long double scaled=(long double)spilled*base;
    return (float)scaled;
}
void priority() {
    Environment environment; // same managers and lifetime order as library_consumer_fixture
    System clock; System* old=g_system; g_system=&clock;
    SettingsRepostitory configuration;
    SettingsRepostitory* oldSettings=settings;settings=&configuration;
    {
        ServerConnection connection(CONNECTIONDEMOMODE_0);
        PlayerReceiver player;
        ObjectReceiver object(&environment.t);
        SpeedReceiver node;
        object_detail::LayoutAccess::physicsNode(&object)=&node;
        SimpleObjectNetworkable networkable;
        networkable.m_object=&object;
        networkable.m_networkableObject=static_cast<io::INetworkableObject*>(&networkable);
        io::NetworkableDescriptor descriptor{};
        descriptor.properties.resize(1); descriptor.properties[0].networkables.push_back(&networkable);
        Mat4 view=Mat4::getIdentity();
        const int saved=std::fegetround();
        for(int mode:{FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO}) {
            std::fesetround(mode);const unsigned before=failures;
            std::uint32_t state=0x8e124675;
            const auto sample=[&]() {
                state=state*1664525u+1013904223u;
                volatile float n=float(int(state>>8)-0x800000);
                return n/65536.0f;
            };
            for(unsigned n=0;n<512;++n) {
                object.position={sample(),sample(),sample()};
                view.m[12]=sample();view.m[13]=sample();view.m[14]=sample();
                node.speed={sample(),sample(),sample()};
                networkable.m_basePriority=.1234567f;
                for(bool raw:{false,true}) {
                    const float expected=reference(object.position,view,node.speed,777,777*777,.5f,raw,networkable.m_basePriority);
                    const float actual=connection.calculateObjectPriority(&descriptor,.5f,&player,view,Vec3::getZero(),777,777*777,raw);
                    check(bits(actual)==bits(expected),"08089275 production object relevance");
                }
            }
            if(mode!=FE_TONEAREST) {std::printf("object relevance matched mode %d diagnostic: %u differences\n",mode,failures-before);failures=before;}
        }
        std::fesetround(saved);
        // Each tiny square is exactly half a binary80 ulp at one. Y^2+X^2
        // rounds to one, then adding Z^2 rounds to one again. Grouping the
        // two tiny squares together first instead rejects this radius gate.
        view=Mat4::getIdentity();
        object.position={1,std::ldexp(1.0f,-32),std::ldexp(1.0f,-32)};
        node.speed={0,0,0};
        check(bits(connection.calculateObjectPriority(&descriptor,.5f,&player,view,Vec3::getZero(),10,1,true))==
            bits(reference(object.position,view,node.speed,10,1,.5f,true,networkable.m_basePriority)),
            "0808904A/9056 range-squared association at a binary80 midpoint");
        object.position={0,0,5};node.speed={std::numeric_limits<float>::quiet_NaN(),0,0};
        check(bits(connection.calculateObjectPriority(&descriptor,.5f,&player,view,Vec3::getZero(),10,100,true))==
            bits(reference(object.position,view,node.speed,10,100,.5f,true,networkable.m_basePriority)),
            "080891AE unordered speed caps at one");
    }
    settings=oldSettings;
    g_system=old;
}
struct GridRecording { Vec3 centre;float offset,minimum,width; };
struct GridReceiver : QuadTreeCuller {
    GridRecording* record;
    explicit GridReceiver(GridRecording* p):record(p) {}
    void initQuadTree(const Vec3& centre,float offset,float minimum,float width) override {
        *record={centre,offset,minimum,width};
    }
};
struct GridFactories : ClassManager {
    GridRecording records[3];unsigned created=0;
    IBase* createInstance(unsigned int cid,unsigned int iid,IBase* outer) override {
        if(cid==CID_BinTreeCuller)return BinTreeCuller::create(iid,outer);
        if(cid!=CID_QuadTreeCuller || iid!=IID_ICuller || created==3)
            retail_seam::unexpectedCallback("GridFactories::createInstance");
        return static_cast<ICuller*>(new GridReceiver(&records[created++]));
    }
};
void grid() {
    Environment environment;
    ObjectManager objects;
    GridFactories factories;
    ClassManager* previous=classManager;classManager=&factories;
    const int saved=std::fegetround();
    for(int mode:{FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO}) {
        std::fesetround(mode);const unsigned before=failures;
        std::uint32_t state=0x9289c341;
        for(unsigned n=0;n<256;++n) {
            state=state*1664525u+1013904223u;
            volatile float low=-float((state>>8)%10000)/137.0f;
            state=state*1664525u+1013904223u;
            volatile float high=float((state>>8)%10000000)/131.0f;
            const Vec2 minimum{low,low},maximum{high,high};
            // 08310353/369 retain the differences through their squares;
            // 39F halves the live root before 3BD's float store. Centre
            // and half-width subsequently reload the float extent copies.
            volatile long double delta=(long double)high-low,squared=delta*delta;
            volatile long double zero=0,first=squared+zero,sum=first+squared,length=root(sum);
            volatile float diagonal=(float)(length*.5L),extent=(float)delta;
            volatile long double half=(long double)extent*.5L,quarter=(long double)extent*.25L;
            volatile float centre=(float)(half+low),width=(float)((half>1000?1000:half)+(long double)diagonal);
            factories.created=0;
            objects.initGrid(minimum,maximum,0,Vec3::getZero());
            check(factories.created==3,"08310239..1030B three dynamic cullers");
            for(const auto& r:factories.records)
                check(bits(r.centre.x)==bits(centre)&&bits(r.centre.z)==bits(centre)&&r.centre.y==0&&
                    bits(r.width)==bits(width)&&bits(r.offset)==bits((float)quarter)&&r.minimum==32,
                    "08310615 production grid diagonal and call arguments");
        }
        if(mode!=FE_TONEAREST) {std::printf("grid matched mode %d diagnostic: %u differences\n",mode,failures-before);failures=before;}
    }
    std::fesetround(saved);classManager=previous;
}
void repair() {
    Environment environment;
    ArmorGLCompTemplate t;
    ArmorGLComp armor(&t);
    auto& points=t.*member(retail_seam::access::RepairPoints{});
    check(armor.isInsideRepairRadius({0,0,0}),"0821BF91 empty repair list");
    const int saved=std::fegetround();
    for(int mode:{FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO}) {
        std::fesetround(mode);const unsigned before=failures;
        std::uint32_t state=0x34598f12;
        const auto sample=[&]() {
            state=state*1664525u+1013904223u;
            volatile float n=float(int(state>>8)-0x800000);return n/65536.0f;
        };
        for(unsigned n=0;n<512;++n) {
            const Vec3 position{sample(),sample(),sample()},centre{sample(),sample(),sample()};
            // 0821BFFE/C003/C008: DE E4/E4/E1 form position minus centre.
            // FSTS copies do not narrow them. C021/C023 add Y^2+X^2,
            // then Z^2; FSQRT remains live through C046's FUCOMPI.
            volatile long double x=(long double)position.x-centre.x,y=(long double)position.y-centre.y,z=(long double)position.z-centre.z;
            volatile long double yy=y*y,xx=x*x,zz=z*z,first=yy+xx,square=first+zz,distance=root(square);
            volatile float radius=(float)distance;
            points.clear();points.push_back({centre,radius});
            check(armor.isInsideRepairRadius(position)==((long double)radius>=distance),"0821C05B production repair radius");
        }
        points.clear();points.push_back({{0,0,0},-1});
        check(!armor.isInsideRepairRadius({0,0,0}),"0821C04A negative radius refuses");
        points[0].radius=std::numeric_limits<float>::quiet_NaN();
        check(!armor.isInsideRepairRadius({0,0,0}),"0821C04A unordered radius refuses");
        if(mode!=FE_TONEAREST) {std::printf("repair matched mode %d diagnostic: %u differences\n",mode,failures-before);failures=before;}
    }
    std::fesetround(saved);
}
}
int main(int argc,char** argv) {
#if !defined(_WIN32) && LDBL_MANT_DIG == 64
    return retail_seam::runFixtureBlocks(argc,argv,"object priority fixture",{{"priority",priority},{"grid",grid},{"repair",repair}},checks,failures);
#else
    std::fputs("object priority fixture requires a POSIX x87 extended-width reference\n",stderr);return 77;
#endif
}
