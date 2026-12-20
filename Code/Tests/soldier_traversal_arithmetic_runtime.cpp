// [TEMP] [CHOSEN, not recovered] Dedicated ELF expression cases; no engine services.
#if DEDICATED && !defined(_MSC_VER)
#include "../BF2/Game/Objects/Game/TraversalArithmetic.h"
#include "../BF2/Game/Objects/Game/RopeForceArithmetic.h"
#include "../BF2/Game/Objects/Game/ZiplineEntryArithmetic.h"
#include "../BF2/Game/Objects/Game/ZiplineUpdateArithmetic.h"
#include "../BF2/Game/Objects/TemplateArithmetic.h"
#include <cstdio>
#include <cstring>
#include <limits>
namespace {
using namespace bf2x87;
using namespace dice::hfe;
using namespace dice::hfe::world;
int checks,failures;
void check(bool ok,const char* name)
{ ++checks; if (!ok) { ++failures; std::fprintf(stderr,"FAIL %s\n",name); } }
bool same(float a,float b)
{ return std::memcmp(&a,&b,sizeof a)==0 || (std::isnan(a)&&std::isnan(b)); }
#if defined(__i386__) || defined(__x86_64__)
// ELF 08188E46..08188E4C / 081784E5..081784FC.
float affine(float a,float b,float c)
{
    float result;
    __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0"
        : "=m"(result) : "m"(a),"m"(b),"m"(c) : "st");
    return result;
}
// ELF 081CBC2C..081CBC5D.
float differenceScale(float current,float previous)
{
    const float scale=0.033333335f; float result;
    __asm__ volatile("flds %1; fsubs %2; fmuls %3; fstps %0"
        : "=m"(result) : "m"(current),"m"(previous),"m"(scale) : "st");
    return result;
}
// ELF 0818918E..081894CB and 081D3751..081D3A7E. Replay the
// arithmetic instructions independently, including incidental vector stores.
Vec3 normalisedDifference(const Vec3& a,const Vec3& b,bool spillUnit)
{
    long double d[3],squared,inverse; float saved[3],unit;
    const float one=1,epsilon=1.1920929e-7f;
    for (int i=0;i<3;++i) {
        const float av=i==0?a.x:i==1?a.y:a.z;
        const float bv=i==0?b.x:i==1?b.y:b.z;
        __asm__ volatile("flds %2; fsubs %3; fsts %1; fstpt %0"
            : "=m"(d[i]),"=m"(saved[i]) : "m"(av),"m"(bv) : "st");
    }
    __asm__ volatile("fldt %1; fmul %%st,%%st; fldt %2; fmul %%st,%%st; faddp; fldt %3; fmul %%st,%%st; faddp; fstpt %0"
        : "=m"(squared) : "m"(d[0]),"m"(d[1]),"m"(d[2]) : "st","st(1)");
    long double difference;
    __asm__ volatile("fldt %2; fsubs %3; fsts %1; fstpt %0"
        : "=m"(difference),"=m"(unit) : "m"(squared),"m"(one) : "st");
    if (epsilon>std::fabs(spillUnit ? static_cast<long double>(unit) : difference))
        return {saved[0],saved[1],saved[2]};
    if (epsilon>std::fabs(squared)) return {0,0,0};
    __asm__ volatile("fldt %1; fsqrt; fdivrs %2; fstpt %0"
        : "=m"(inverse) : "m"(squared),"m"(one) : "st");
    float result[3];
    for (int i=0;i<3;++i) {
        float value;
        __asm__ volatile("flds %1; fldt %2; fmulp; fstps %0"
            : "=m"(value) : "m"(saved[i]),"m"(inverse) : "st","st(1)");
        result[i]=value;
    }
    return {result[0],result[1],result[2]};
}
bool sameVector(const Vec3& a,const Vec3& b)
{ return same(a.x,b.x)&&same(a.y,b.y)&&same(a.z,b.z); }
// ELF 0816B3B9..0816B3BF / 0816B3F0..0816B3F6.
float expanded(float point,float radius)
{
    float result;
    if (point<0) {
        __asm__ volatile("flds %1; fsubs %2; fsubs %2; fstps %0"
            : "=m"(result) : "m"(point),"m"(radius) : "st");
    } else {
        __asm__ volatile("flds %2; fadd %%st,%%st; fadds %1; fstps %0"
            : "=m"(result) : "m"(point),"m"(radius) : "st");
    }
    return result;
}
// ELF 0817DAF4..0817DB0A.
float segmentStep(float speed,float length)
{
    float result; const float hundred=100;
    long double quotient;
    __asm__ volatile("flds %2; fmuls %3; fdivrs %1; fstpt %0"
        : "=m"(quotient) : "m"(speed),"m"(length),"m"(hundred) : "st");
    __asm__ volatile("fldt %1; fstps %0" : "=m"(result) : "m"(quotient) : "st");
    return quotient>1 ? 1 : result;
}
// ELF 08178308..08178346: product spill differs by component.
float force(float old,float direction,long double impulse,bool spill)
{
    long double value; float saved,result;
    __asm__ volatile("flds %1; fldt %2; fmulp; fstpt %0"
        : "=m"(value) : "m"(direction),"m"(impulse) : "st","st(1)");
    if (spill) {
        __asm__ volatile("fldt %1; fstps %0" : "=m"(saved) : "m"(value) : "st");
        value=saved;
    }
    __asm__ volatile("fldt %1; fadds %2; fstps %0"
        : "=m"(result) : "m"(value),"m"(old) : "st");
    return result;
}
unsigned seed=0x8178220;
float sample()
{
    seed=seed*1664525u+1013904223u;
    const unsigned bits=(seed&0x807fffffu)|((116+(seed>>24)%22)<<23);
    float result; std::memcpy(&result,&bits,sizeof result); return result;
}
#endif
}
int soldierTraversalArithmeticChecks()
{
#if defined(__i386__) || defined(__x86_64__)
    for (int i=0;i<4000;++i) {
        const float a=sample(),b=sample(),c=sample();
        check(same(traversal_arithmetic::ladderPosition(c,a,b),affine(a,b,c)),"08188E4C ladder live product and sum");
        check(same(rope_force_arithmetic::dropY(a,b),affine(0.1f,a,b)),"081784FC rope drop live product");
        check(same(template_arithmetic::expandedPoint(a,b),expanded(a,b)),"0816B3BF template radius association");
        check(same(traversal_arithmetic::segmentStep(a,b),segmentStep(a,b)),"0817DB02 live quotient before clamp");
        const Vec3 speed=traversal_arithmetic::rotationalSpeed({a,0,0},{b,0,0});
        check(same(speed.x,differenceScale(a,b)),"081CBC2C live rotation difference before product");
        const Vec3 old{sample(),sample(),sample()},direction{a,b,c};
        check(sameVector(traversal_arithmetic::normalisedDifference(direction,old),normalisedDifference(direction,old,true)),
              "0818918E live norm with stored unit comparison");
        check(sameVector(traversal_arithmetic::normalisedDifference(direction,old,true,false),normalisedDifference(direction,old,false)),
              "081D37BD live unit comparison");
        const long double impulse=static_cast<long double>(sample())/3;
        Vec3 actual=old;
        rope_force_arithmetic::addImpulse(actual,direction,impulse);
        check(same(actual.x,force(old.x,a,impulse,false))&&same(actual.y,force(old.y,b,impulse,true))&&
              same(actual.z,force(old.z,c,impulse,true)),"08178321..08178346 rope force stores");
    }
    const float nan=std::numeric_limits<float>::quiet_NaN();
    check(std::isnan(traversal_arithmetic::ladderState(nan,0,1)),"08188DD9 unordered state passes through clamp");
    check(traversal_arithmetic::ladderState(12,2,5)==1,"08188DDB high state clamps");
    check(traversal_arithmetic::ladderState(-1,0,5)==0,"08188DD3 negative state clamps");
    check(same(traversal_arithmetic::ladderPosition(-16777216,16777216,1.00000011920928955078125f),2),
          "08188E49 cancellation after live product");
    const Vec3 start{0,0,0},end{3,4,0};
    check(traversal_arithmetic::ziplineLength(start,end)==5,"081D0BC9 stored line root");
    check(traversal_arithmetic::ziplineState({0,0,0},{3,4,0},10)==0.5f,"081D0C20 live numerator division");
    const Vec3 position=traversal_arithmetic::ziplinePosition(start,end,1);
    check(same(position.x,3)&&same(position.y,3.93f)&&same(position.z,0),"081D0DC2 zipline endpoint stores");
    float length,squared;
    rope_force_arithmetic::segmentLength(1,3,length,squared);
    long double quotient;
    const float one=1,three=3;
    __asm__ volatile("flds %1; fdivs %2; fstpt %0" : "=m"(quotient) : "m"(one),"m"(three) : "st");
    check(length==float(quotient)&&squared==float(quotient*quotient),"08177F75..08177F7D length copy does not feed square");
    check(template_arithmetic::nonzeroOffset(1.0e-30f,0,0),"081F0C73 live square does not underflow to zero");
    check(rope_force_arithmetic::heightInRange(2,1,1,1),"0817A980 inclusive height endpoints");
    check(!rope_force_arithmetic::heightInRange(nan,1,0,2),"0817A98C unordered height rejected");
    const Vec3 speed=traversal_arithmetic::rotationalSpeed({16777216,0,0},{-1,0,0});
    check(same(speed.x,differenceScale(16777216,-1)),
          "081CBC2C live rotation difference before product");
    check(zipline_entry_arithmetic::segmentDistance({0,0,0},{10,0,0},{5,2,0})==4,
          "081D277F..081D2830 inside projection remains live");
    check(zipline_entry_arithmetic::segmentDistance({0,0,0},{10,0,0},{11,0,0})==-1,
          "081D2715 outside projection sentinel");
    check(zipline_entry_arithmetic::segmentDistance({0,0,0},{0,0,0},{0,0,0})==-1,
          "081D2835 degenerate projection sentinel");
    check(zipline_entry_arithmetic::longEnough({0,0,0},{nan,0,0},100),
          "081D2345 unordered minimum length passes");
    Vec3 accumulated{1,2,3};
    const float slopeSpeed=zipline_update_arithmetic::integrate(accumulated,{0,-1,0},0.5f);
    check(same(accumulated.x,1)&&same(accumulated.y,1.51f)&&same(accumulated.z,3),
          "081D38A4..081D38C1 accumulated component stores");
    const float slope=.98000002f,dt=.5f,two=2,nine=9;
    float expectedSpeed;
    __asm__ volatile("flds %1; fchs; fmuls %2; fadds %3; fmul %%st,%%st; fld1; faddp; fadds %4; fsqrt; fstps %0"
        : "=m"(expectedSpeed) : "m"(slope),"m"(dt),"m"(two),"m"(nine) : "st","st(1)");
    check(same(slopeSpeed,expectedSpeed),"081D38CC speed root of live integrated components");
#else
    check(false,"x87 instruction cases require x86");
#endif
    std::printf("traversal arithmetic: %d checks, %d failures\n",checks,failures);
    return failures;
}
#endif
