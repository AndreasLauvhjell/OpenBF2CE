// [TEMP] [CHOSEN, not recovered] Real area-object calls with an instruction-width oracle.
#include "physics_node_fixture.h"
#include "effect_bundle_fixture.h"
#include "exit_game_query.h"
#include "callback_boundaries.h"
#include "fixture_blocks.h"
#include "member_access.h"
#include "../../BF2/Game/Objects/Game/AreaObject.h"
#include "../../BF2/Game/Objects/GameLogicComp/ArmorGLComp.h"
#include "../../BF2/Game/Objects/GameLogicComp/ArmorGLCompTemplate.h"
#include "../../BF2/Game/Objects/TemplateLeaves.h"
#include "../../BF2/Game/Objects/Fx/EffectBundleTemplate.h"
#include "../../BF2/Physics/ResponsePhysicsManager.h"
#include <cfenv>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>

using namespace dice::hfe;
using namespace dice::hfe::world;
namespace dice { namespace hfe { namespace world {
extern ResponsePhysicsManager* responsePhysicsManager;
} } }
namespace retail_seam { namespace access {
RETAIL_MEMBER(AreaTransform, AreaObject, Mat4, m_areaTransformation)
RETAIL_MEMBER(ArmorTemplateHealth, ArmorGLCompTemplate, float, m_hitPoints)
} }
namespace {
unsigned checks, failures;
void check(bool value, const char* name)
{ ++checks; if (!value) { ++failures; std::fprintf(stderr,"FAIL %s\n",name); } }
unsigned bits(float value) { unsigned out; std::memcpy(&out,&value,4); return out; }
struct Logic : retail_seam::CoolingLogicBoundary { bool isServer() const override { return true; } };
struct ResponseScope {
    ResponsePhysicsManager responses;
    ResponsePhysicsManager* old = responsePhysicsManager;
    ResponseScope() { responsePhysicsManager = &responses; }
    ~ResponseScope() { responsePhysicsManager = old; }
};
// Same managers, anchor and lifetime order as object_phase_fixture.cpp.
struct Environment {
    retail_seam::PhysicsNodeFixture physics;
    ResponseScope responses;
    EffectBundleTemplate anchorTemplate;
    retail_seam::EffectBundleFixture anchor{&anchorTemplate};
    retail_seam::ExitGameQuery query;
    Logic logic;
    IGame* oldGame = game;
    IGameLogic* oldLogic = gameLogic;
    Environment() { game = &query; gameLogic = &logic; }
    ~Environment() { game = oldGame; gameLogic = oldLogic; }
};
struct Area : AreaObject {
    Mat4 transform = Mat4::getIdentity();
    unsigned queries = 0;
    explicit Area(const AreaObjectTemplate* t) : AreaObject(t) {}
    const Mat4& getAbsoluteTransformation() const override {
        ++const_cast<Area*>(this)->queries;
        return transform;
    }
    ~Area() { Object::destroy(false); }
};
long double root(long double argument)
{
#if defined(__i386__) || defined(__x86_64__)
    long double out;
    __asm__ volatile("fldt %1; fsqrt; fstpt %0" : "=m"(out) : "m"(argument) : "st", "cc");
    return out;
#else
    return std::sqrt(argument);
#endif
}
// ELF 0816AE15..0816AE89: non-popping endpoint/difference copies; live squared
// differences. 0816AEA5..0816AEF9 reloads the float differences for 1/length,
// retaining the normalized lanes and projection. 0816B00E is DE E9: the
// endpoint branch subtracts the saved zero from the endpoint in ST1 and pops.
// 0816B037..0816B081 publishes a float point and squares its live lanes;
// 0816AF3F is the selected float distance store. No production helper is used.
Vec2 expected(const AreaObjectTemplate& t, float x, float z)
{
    float best = 6666666500.0f;
    Vec2 out{0,0};
    for (std::size_t i=0;i<t.m_linePoints.size();++i) {
        const Vec2 a=t.m_linePoints[i], b=t.m_linePoints[(i+1)%t.m_linePoints.size()];
        volatile long double sx=(long double)x+a.x, sz=(long double)z+a.y;
        volatile long double ex=(long double)x+b.x, ez=(long double)z+b.y;
        volatile float savedSX=(float)sx, savedSZ=(float)sz;
        volatile float savedEX=(float)ex, savedEZ=(float)ez;
        volatile long double dx=ex-sx, dz=ez-sz;
        volatile float savedDX=(float)dx, savedDZ=(float)dz;
        volatile float backX=(float)(0.0L-sx), backZ=(float)(0.0L-sz);
        volatile long double xx=dx*dx, zz=dz*dz, square=xx+zz;
        volatile long double length=root(square), inverse=1.0L/length;
        volatile long double ux=(long double)savedDX*inverse, uz=(long double)savedDZ*inverse;
        volatile long double px=ux*backX, pz=uz*backZ, projection=px+pz;
        Vec2 point;
        volatile long double distance;
        if (0.0L>projection) {
            point={savedSX,savedSZ};
            volatile long double a2=(long double)backX*backX, b2=(long double)backZ*backZ;
            distance=a2+b2;
        } else if (projection>length) {
            point={savedEX,savedEZ};
            volatile long double a2=(long double)savedEX*savedEX, b2=(long double)savedEZ*savedEZ;
            distance=a2+b2;
        } else {
            volatile long double a2=ux*projection, b2=uz*projection;
            volatile long double cx=a2+savedSX, cz=b2+savedSZ;
            point={(float)cx,(float)cz};
            volatile long double cx2=cx*cx, cz2=cz*cz;
            distance=cx2+cz2;
        }
        if ((long double)best>distance) { best=(float)distance; out=point; }
    }
    return out;
}
void arithmetic()
{
    Environment environment;
    AreaObjectTemplate t;
    t.m_areaBounds.m_min={-1e20f,-1e20f,-1e20f};
    t.m_areaBounds.m_max={1e20f,1e20f,1e20f};
    t.m_triggerRadius=1e10f;
    Area object(&t);
    Mat4& result=object.*member(retail_seam::access::AreaTransform{});
    const int previous=std::fegetround();
    for (int mode : {FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO}) {
        std::fesetround(mode);
        const unsigned before=failures;
        std::uint32_t state=0x4f12ca71u;
        for (unsigned n=0;n<512;++n) {
            const auto sample=[&]() {
                state=state*1664525u+1013904223u;
                volatile float numerator=float(int(state>>8)-0x800000);
                return numerator/65536.0f;
            };
            t.m_linePoints.clear();
            for (unsigned i=0;i<4;++i) t.m_linePoints.push_back({sample(),sample()});
            object.transform.m[12]=sample(); object.transform.m[14]=sample();
            object.transform.m[13]=17;
            const Vec2 reference=expected(t,object.transform.m[12],object.transform.m[14]);
            result.m[12]=91; result.m[13]=92; result.m[14]=93;
            const unsigned oldQueries=object.queries;
            object.handleFrameUpdate(0);
            check(bits(result.m[12])==bits(reference.x)&&bits(result.m[14])==bits(reference.y)&&
                result.m[13]==17&&object.queries==oldQueries+1,"0816AE15..0816AFC4 real area projection");
        }
        if (mode!=FE_TONEAREST) {
            std::printf("area object matched mode %d diagnostic: %u differences\n",mode,failures-before);
            failures=before;
        }
    }
    std::fesetround(previous);
    t.m_linePoints.clear(); result.m[12]=91;
    object.handleFrameUpdate(0);
    check(result.m[12]==91,"0816AD5D fewer than three points leaves area transform");
    t.m_linePoints={{0,0},{0,0},{0,0}};
    object.handleFrameUpdate(0);
    check(result.m[12]==0&&result.m[14]==0,"0816AEF9 degenerate segments retain default nearest point");
}
void armorDirection()
{
    Environment environment;
    ArmorGLCompTemplate t;
    t.*member(retail_seam::access::ArmorTemplateHealth{})=1;
    ArmorGLComp armor(&t);
    const int previous=std::fegetround();
    for (int mode : {FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO}) {
        std::fesetround(mode);
        const unsigned before=failures;
        // 0821B93B/94A/951 publish the input; the live Y/X/Z squared sum
        // feeds both the signed float sum-1 store at 96A and FSQRT at B9B4.
        // The reciprocal is DE F1 at B9C0; only its scaled lanes store float.
        for (Vec3 input : {Vec3{1,1,1}, Vec3{1,.0001f,.0002f}, Vec3{0,0,0},
                Vec3{1e30f,2e30f,3e30f}, Vec3{.7f,.7f,.000001f}, Vec3{.00001f,.00002f,.00003f}}) {
            volatile long double x=input.x,y=input.y,z=input.z;
            volatile long double yy=y*y,xx=x*x,zz=z*z,first=yy+xx,square=first+zz;
            volatile float difference=(float)(square-1.0L);
            Vec3 reference=input;
            if (!(std::fabs(difference)<std::numeric_limits<float>::epsilon())) {
                if (std::fabs(square)<std::numeric_limits<float>::epsilon()) reference={0,0,0};
                else {
                    volatile long double length=root(square), inverse=1.0L/length;
                    volatile long double rx=x*inverse,ry=y*inverse,rz=inverse*z;
                    reference={(float)rx,(float)ry,(float)rz};
                }
            }
            armor.setLastHitDirection(input,true);
            const Vec3 actual=armor.getLastHitDirection();
            check(bits(actual.x)==bits(reference.x)&&bits(actual.y)==bits(reference.y)&&bits(actual.z)==bits(reference.z),
                  "0821B92E..0821B9D7 real armor direction norm");
        }
        if (mode!=FE_TONEAREST) {
            std::printf("armor direction matched mode %d diagnostic: %u differences\n",mode,failures-before);
            failures=before;
        }
    }
    std::fesetround(previous);
}
}
int main(int argc,char** argv)
{
#if !defined(_WIN32) && LDBL_MANT_DIG == 64
    return retail_seam::runFixtureBlocks(argc,argv,"library consumer fixture",
        {{"area",arithmetic},{"armorDirection",armorDirection}},checks,failures);
#else
    std::fputs("library consumer fixture requires a native POSIX x87 extended-width reference\n",stderr);
    return 77;
#endif
}
