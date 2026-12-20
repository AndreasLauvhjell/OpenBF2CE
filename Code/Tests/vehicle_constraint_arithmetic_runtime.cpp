// [TEMP] [CHOSEN, not recovered] ELF instruction subsets without engine services.
#include "../BF2/Physics/VehicleFrictionArithmetic.h"
#include "../BF2/Animation/BoneAnimation/RagDollTemplateArithmetic.h"
#include "../BF2/AI/AIDLL/AI/AIUtils/PointDistanceArithmetic.h"
#include <cfenv>
#include <cstdio>
#include <cstring>
#include <limits>
#include <initializer_list>

#if DEDICATED && !defined(_MSC_VER)
namespace {
using namespace dice::hfe;
using namespace dice::hfe::world::response_arithmetic;
namespace vehicle=dice::hfe::world::vehicle_friction_arithmetic;
namespace constraint=dice::anim::ragdoll_constraint_arithmetic;
namespace distance=dice::hfe::ai::point_distance_arithmetic;
int checks,failures;
unsigned bits(float value) { unsigned result; std::memcpy(&result,&value,4); return result; }
float value(unsigned bits) { float result; std::memcpy(&result,&bits,4); return result; }
bool same(float a,float b) { return bits(a)==bits(b)||(std::isnan(a)&&std::isnan(b)); }
bool same(Vec3 a,Vec3 b) { return same(a.x,b.x)&&same(a.y,b.y)&&same(a.z,b.z); }
bool same(long double a,Real b) { return a==b||(std::isnan(a)&&bf2x87::isNaN(b)); }
void check(bool ok,const char* name)
{ ++checks; if (!ok) { if (failures<12) std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
constraint::Terms prepared(float ab,Real last,bool dihedral=false)
{
    float savedLast,radians;
    return constraint::prepare(ab,last,0,dihedral,savedLast,radians);
}
#if defined(__x86_64__)
// ELF 0836D8A2..0836D912: per-lane FMUL/FADD with an FST copy only.
long double added(float force,float along,float sound,float& saved)
{
    long double result; const float half=0.5f;
    __asm__ volatile("flds %4; fmuls %5; fmuls %3; fadds %2; fsts %0; fstpt %1"
        : "=m"(saved),"=m"(result) : "m"(force),"m"(along),"m"(sound),"m"(half) : "st");
    return result;
}
// ELF 0836DE24..0836DEAB: FST copies do not narrow any axis lane.
long double difference(float a,float b)
{
    float copy; long double result;
    __asm__ volatile("flds %2; fsubs %3; fsts %0; fstpt %1"
        : "=m"(copy),"=m"(result) : "m"(a),"m"(b) : "st");
    return result;
}
// ELF 0836D924..0836D94B / 0836DC30..0836DC72, factored at the
// live-register inputs. The denominator tests its binary32 copy.
Vec3 projection(const long double* live,const long double* axis)
{
    long double denominator,ratio; float tested; Vec3 result{};
    __asm__ volatile("fldt (%2); fmul %%st(0); fldt 16(%2); fmul %%st(0); faddp; "
        "fldt 32(%2); fmul %%st(0); faddp; fsts %0; fstpt %1"
        : "=m"(tested),"=m"(denominator) : "r"(axis),"m"(*(const long double(*)[3])(axis)) : "st","st(1)");
    if (!(std::fabs(tested)>FLT_EPSILON)) return result;
    __asm__ volatile("fldt 16(%1); fldt 16(%2); fmulp; fldt (%1); fldt (%2); fmulp; faddp; "
        "fldt 32(%1); fldt 32(%2); fmulp; faddp; fldt %3; .byte 0xde,0xf9; fstpt %0"
        : "=m"(ratio) : "r"(live),"r"(axis),"m"(denominator),"m"(*(const long double(*)[3])(live)),"m"(*(const long double(*)[3])(axis)) : "st","st(1)","st(2)");
    __asm__ volatile("fldt %1; fldt (%2); fmul %%st(1); fstps (%3); "
        "fldt 16(%2); fmul %%st(1); fstps 4(%3); fldt 32(%2); fmulp; fstps 8(%3)"
        : "=m"(result) : "m"(ratio),"r"(axis),"r"(&result) : "memory","st","st(1)");
    return result;
}
// AI ELF 001EDC82..001EDC9B / 003A19E8..003A1A01: live differences,
// (dy^2 + dx^2) + dz^2, with binary32 difference copies on the side.
long double square(const Vec3& p,const Vec3& q)
{
    float copy; long double result;
    __asm__ volatile("flds 4(%2); fsubs 4(%3); fsts %0; fmul %%st(0); "
        "flds (%2); fsubs (%3); fsts %0; fmul %%st(0); faddp; "
        "flds 8(%2); fsubs 8(%3); fsts %0; fmul %%st(0); faddp; fstpt %1"
        : "=m"(copy),"=m"(result) : "r"(&p),"r"(&q),"m"(*(const float(*)[3])(&p)),"m"(*(const float(*)[3])(&q)) : "st","st(1)");
    return result;
}
long double margin(long double squared)
{
    long double result; const float extra=0.05f;
    __asm__ volatile("fldt %1; fsqrt; fadds %2; fstpt %0"
        : "=m"(result) : "m"(squared),"m"(extra) : "st");
    return result;
}
long double boneLength(long double squared)
{
    long double result;
    __asm__ volatile("fldt %1; fsqrt; fstpt %0" : "=m"(result) : "m"(squared) : "st");
    return result;
}
// ELF 08340AA0..08340AF0 / 08340CA9..08340CE0: AB^2 spills before
// adding live BC^2/CD^2; doubled AB*BC/CD and that sum spill across COSF.
constraint::Terms terms(float ab,long double last)
{
    constraint::Terms result; float abSquared;
    __asm__ volatile("flds %2; fmul %%st(0); fstps %0; "
        "fldt %3; fmuls %2; fadd %%st(0); fstps %1"
        : "=m"(abSquared),"=m"(result.twiceProduct) : "m"(ab),"m"(last) : "st");
    __asm__ volatile("fldt %1; fmul %%st(0); fadds %2; fstps %0"
        : "=m"(result.squareSum) : "m"(last),"m"(abSquared) : "st");
    return result;
}
long double constraintDistance(const constraint::Terms& t,float cosine)
{
    long double result;
    __asm__ volatile("flds %1; fmuls %2; fsubrs %3; fsqrt; fstpt %0"
        : "=m"(result) : "m"(cosine),"m"(t.twiceProduct),"m"(t.squareSum) : "st");
    return result;
}
// ELF 0836D0D4..0836D176: restore original lanes, test their norm, then
// scale that buffer. Inputs here select the finite, clipping arm.
Vec3 sliding(const Vec3& original,float limit)
{
    Vec3 result=original;
    __asm__ volatile("flds (%1); fmul %%st(0); flds 4(%1); fmul %%st(0); faddp; "
        "flds 8(%1); fmul %%st(0); faddp; fsqrt; flds %2; fabs; fdivp; "
        "flds (%1); fmul %%st(1); fstps (%3); flds 4(%1); fmul %%st(1); fstps 4(%3); "
        "fmuls 8(%1); fstps 8(%3)"
        : "=m"(result) : "r"(&original),"m"(limit),"r"(&result) : "memory","st","st(1)");
    return result;
}
unsigned state=0x836d8d4u;
float sample()
{
    state=state*1664525u+1013904223u;
    return value((state&0x807fffffu)|((121+(state>>24)%12)<<23));
}
#endif
}

int vehicleConstraintArithmeticChecks()
{
#if defined(__x86_64__)
    std::fenv_t environment; std::fegetenv(&environment);
    std::fesetround(FE_TONEAREST);
    const Vec3 force{value(0xc00c6775),value(0x40056a20),value(0x3fca9433)};
    const Vec3 along{value(0xbfbc1b64),value(0xbce05fe6),value(0xbe9b29d8)};
    const Vec3 normal{value(0x3fddbd52),value(0xc01bf53a),value(0xc0351d54)};
    const float sound=value(0x3f26cecc);
    Vec3 saved=force;
    const Vec3 part=vehicle::trackNormalPart(saved,along,sound,normal);
    check(bits(part.x)==0xbfb5b2ecu,"tracked live force projection counterexample");
    const Vector addedForce=plus(load(force),times(load(along),mul(wide(sound),wide(.5f))));
    const Vec3 oldPart=stored(projectOn({wide(saved.x),wide(saved.y),addedForce.z},load(normal)));
    check(bits(oldPart.x)==0xbfb5b2edu,"tracked rounded force differs");
    const Vec3 original{3,4,0}; Vec3 clipped=original;
    clipContactFriction(clipped,load(original),wide(2));
    Vec3 oldClipped=clipped;
    clipContactFriction(oldClipped,load(original),wide(1));
    vehicle::slidingAfterGrip(clipped,original,wide(1));
    check(same(clipped,sliding(original,1)) && same(clipped,Vec3{.6f,.8f,0}) &&
        !same(oldClipped,clipped),"car second clamp restores original output");
    vehicle::slidingAfterGrip(clipped,original,wide(6));
    check(same(clipped,original),"car second clamp restores even without scaling");
    const float nan=std::numeric_limits<float>::quiet_NaN();
    Real oldGain=wide(nan);
    if (!less(oldGain,wide(1))) oldGain=wide(1);
    if (less(oldGain,wide(-1))) oldGain=wide(-1);
    check(bf2x87::isNaN(vehicle::clampSlope(wide(nan))) &&
        std::isnan(vehicle::drive(wide(1),1,nan,1)) && store(add(oldGain,wide(1)))==2,
        "car unordered slope survives both clamps");
    check(same(stored(vehicle::project(load(force),load({nan,0,0}))),Vec3{0,0,0}),
        "car and track unordered denominator rejects");
    check(!lessEqual(wide(std::fabs(nan)),wide(FLT_EPSILON)),
        "old unordered denominator predicate accepts");
    const Vec3 position{1,0,0},point{0x1p-30f,0,0};
    const Real liveSquare=distance::squared(position,point);
    check(store(liveSquare)==1 && !greaterEqual(liveSquare,wide(1)) &&
        square(position,point)<1,"AI estimate and direct non-flat live lower bound");
    const float oldDelta=position.x-point.x;
    check(oldDelta*oldDelta>=1,"AI old non-flat lower bound differs");
    check(!distance::reachesEnd(position,{0x1p-24f,0,0},1.05f),"AI live root margin below stored length");
    const float dx=1-0x1p-24f;
    check(std::sqrt(dx*dx)+.05f>=1.05f,"AI old rounded root margin differs");

    const Vec3 lateralRight{-0x1.5ad896p+5f,-0x1.6caa5cp-4f,0x1.3f356ap-6f};
    const Vec3 lateralNormalPart{0x1.b5d92p-3f,-0x1.bcad5ep-4f,0x1.b42884p+5f};
    const Vec3 lateralTangent{-0x1.0c8d72p+4f,0x1.fe8188p+3f,-0x1.aeaaa6p+4f};
    const Vec3 lateralResult=vehicle::lateralPart(lateralTangent,lateralRight,lateralNormalPart);
    Vector roundedLateral=dice::hfe::world::moment_arithmetic::difference(lateralRight,lateralNormalPart);
    roundedLateral.z=wide(store(roundedLateral.z));
    check(bits(lateralResult.x)==0xc19d66f5u && bits(lateralResult.y)==0x3c10871fu &&
        bits(lateralResult.z)==0xc1c4e42du &&
        !same(lateralResult,stored(projectOn(load(lateralTangent),roundedLateral))),
        "lateral live Z projection counterexample");
    const Real liveBone=wide(0xa.104226083479675p+1L);
    const auto liveTerms=prepared(0x1.aa2b3p+5f,liveBone);
    const auto roundedTerms=prepared(0x1.aa2b3p+5f,wide(store(liveBone)));
    check(bits(liveTerms.twiceProduct)==0x45060606u && bits(liveTerms.squareSum)==0x454aae7eu &&
        bits(roundedTerms.twiceProduct)==0x45060605u,"angular live BC product counterexample");
    check(bits(prepared(0x1.aa2b3p+5f,liveBone,true).twiceProduct)==0x45060606u && bits(roundedTerms.twiceProduct)==0x45060605u,
        "dihedral live CD product counterexample");

    int lateralDistinctions=0,angularDistinctions=0,dihedralDistinctions=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (int i=0;i<5000;++i) {
            const Vec3 a{sample(),sample(),sample()},b{sample(),sample(),sample()},n{sample(),sample(),sample()};
            const float s=sample(); Vec3 f=a,expectedSaved;
            const long double sum[3]={added(a.x,b.x,s,expectedSaved.x),added(a.y,b.y,s,expectedSaved.y),
                added(a.z,b.z,s,expectedSaved.z)};
            const long double axis[3]={n.x,n.y,n.z};
            check(same(vehicle::trackNormalPart(f,b,s,n),projection(sum,axis)) && same(f,expectedSaved),
                "ELF tracked live sum and projection");
            const long double lateral[3]={difference(a.x,b.x),difference(a.y,b.y),difference(a.z,b.z)};
            const long double tangent[3]={n.x,n.y,n.z};
            const Vec3 actual=vehicle::lateralPart(n,a,b);
            check(same(actual,projection(tangent,lateral)),"ELF lateral live axis and stored projection");
            Vector oldLateral=dice::hfe::world::moment_arithmetic::difference(a,b);
            oldLateral.z=wide(store(oldLateral.z));
            if (!same(actual,stored(projectOn(load(n),oldLateral)))) {
                ++lateralDistinctions;
            }
            check(same(square(a,b),distance::squared(a,b)),"AI complete live distance square");
            check(distance::reachesEnd(a,b,s)==(margin(square(a,b))>=s),"AI live root and margin comparison");
            const long double last=boneLength(square(a,b));
            const float ab=std::fabs(s);
            const auto expected=terms(ab,last),got=prepared(ab,wide(last));
            const auto dihedral=prepared(ab,wide(last),true);
            check(same(got.twiceProduct,expected.twiceProduct)&&same(got.squareSum,expected.squareSum),
                "ELF angular and dihedral live products and spills");
            check(same(dihedral.twiceProduct,expected.twiceProduct)&&same(dihedral.squareSum,expected.squareSum),
                "ELF dihedral live products and spills");
            const auto narrowed=prepared(ab,wide(store(wide(last))));
            if (!same(got.twiceProduct,narrowed.twiceProduct)||!same(got.squareSum,narrowed.squareSum)) {
                ++angularDistinctions; ++dihedralDistinctions;
            }
            check(same(constraintDistance(expected,.25f),constraint::distance(got,.25f)),
                "ELF constraint after supplied binary32 cosine");
        }
    }
    check(lateralDistinctions>0,"lateral Z premature store counterexamples exercised");
    check(angularDistinctions>0,"angular BC premature store counterexamples exercised");
    check(dihedralDistinctions>0,"dihedral CD premature store counterexamples exercised");
    std::fesetenv(&environment);
#else
    check(false,"x87 instruction cases require x86");
#endif
    std::printf("vehicle and constraint arithmetic: %d checks, %d failures\n",checks,failures);
    return failures;
}
#endif
