// [TEMP] [CHOSEN, not recovered] Dedicated ELF deployment and mission instruction checks.
#if DEDICATED && !defined(_MSC_VER)
#include "../BF2/Game/Objects/Game/ZiplineInitArithmetic.h"
#include "../BF2/Game/Objects/Game/MissionArithmetic.h"
#include "x87_reference/library_policy_oracle.h"
#include <cstdio>
#include <cstring>
#include <limits>
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
int checks,failures;
void check(bool ok,const char* label)
{ ++checks; if (!ok) { ++failures; std::fprintf(stderr,"FAIL %s\n",label); } }
bool same(float a,float b) { return std::memcmp(&a,&b,4)==0 || (std::isnan(a)&&std::isnan(b)); }
#if defined(__i386__) || defined(__x86_64__)
// ELF 081CB36C..081CB434: stored dot, live roots and denominator, stored acosf argument.
float angle(float a0,float a1,float b0,float b1)
{
    float dot,argument; long double denominator;
    __asm__ volatile("flds %1; fmuls %3; flds %2; fmuls %4; faddp; fstps %0"
        : "=m"(dot) : "m"(a0),"m"(a1),"m"(b0),"m"(b1) : "st","st(1)");
    __asm__ volatile("flds %2; fmul %%st(0); flds %1; fmul %%st(0); faddp; fsqrt; "
        "flds %3; fmul %%st(0); flds %4; fmul %%st(0); faddp; fsqrt; fmulp; fstpt %0"
        : "=m"(denominator) : "m"(a0),"m"(a1),"m"(b0),"m"(b1) : "st","st(1)","st(2)");
    if (denominator==0) return 0;
    long double cosine;
    __asm__ volatile("fldt %1; flds %2; fdivp; fstpt %0" : "=m"(cosine) : "m"(denominator),"m"(dot) : "st","st(1)");
    if (cosine>1) return 0;
    if (-1>cosine) cosine=-1;
    __asm__ volatile("fldt %1; fstps %0" : "=m"(argument) : "m"(cosine) : "st");
    return library_policy_oracle::stored(x87ref::Op::Acosf,argument);
}
// ELF 081CB872..081CB88C: two multiplies with no intermediate float store.
float step(int direction,float radians)
{
    float converted; const float degrees=57.295776f; float result;
    __asm__ volatile("cvtsi2ssl %1, %%xmm0; movss %%xmm0, %0" : "=m"(converted) : "r"(direction) : "xmm0");
    __asm__ volatile("flds %1; fmuls %2; fmuls %3; fstps %0"
        : "=m"(result) : "m"(converted),"m"(radians),"m"(degrees) : "st");
    return result;
}
// ELF 081CE7D6..081CE82A: start Y remains live through subtraction and squared length.
long double spanLength(const Vec3& endpoint,const Vec3& translation)
{
    long double result; const float lift=1.6f;
    __asm__ volatile("flds (%1); fsubs (%2); fmul %%st(0); "
        "flds %3; fadds 4(%2); fsubrs 4(%1); fmul %%st(0); faddp; "
        "flds 8(%1); fsubs 8(%2); fmul %%st(0); faddp; fsqrt; fstpt %0"
        : "=m"(result) : "r"(&endpoint),"r"(&translation),"m"(lift),"m"(*(const float(*)[3])(&endpoint)),"m"(*(const float(*)[3])(&translation)) : "st","st(1)");
    return result;
}
unsigned randomState=0x81cb36cu;
float sample()
{
    randomState=randomState*1664525u+1013904223u;
    const unsigned raw=(randomState&0x807fffffu)|((120+(randomState>>24)%12)<<23);
    float result; std::memcpy(&result,&raw,4); return result;
}
#endif
}
int main()
{
#if defined(__i386__) || defined(__x86_64__)
    for (int i=0;i<4000;++i) {
        const float a0=sample(),a1=sample(),b0=sample(),b1=sample();
        check(same(mission_arithmetic::angle(a0,a1,b0,b1),angle(a0,a1,b0,b1)),"081CB434 projected angle");
        check(same(mission_arithmetic::step(static_cast<int>(randomState),b0),step(static_cast<int>(randomState),b0)),"081CB88C turn step");
        const Vec3 endpoint{a0,a1,b0},translation{b1,b0,a0};
        const auto liveStart=zipline_init_arithmetic::start(translation);
        const auto delta=zipline_init_arithmetic::difference(endpoint,liveStart);
        check(drag_arithmetic::root(zipline_init_arithmetic::squared(delta))==spanLength(endpoint,translation),"081CE81A live deployment span");
    }
    const float nan=std::numeric_limits<float>::quiet_NaN();
    check(std::isnan(mission_arithmetic::angle(nan,1,1,1)),"081CB41B unordered cosine reaches acosf");
    check(mission_arithmetic::angle(0,0,1,1)==0,"081CB405 zero denominator");
    const auto start=zipline_init_arithmetic::start({0,16777216,0});
    check(bf2x87::store(start.y)==16777218 && start.y!=bf2x87::wide(16777218),"081CE7CE stored start keeps live Y");
    float savedScale;
    const Vec3 scaled=zipline_init_arithmetic::scaleAxis({1,1,1},1.1f,1.1f,savedScale);
    check(scaled.x==savedScale&&scaled.y==savedScale&&scaled.z==savedScale,"081CEB28..081CEB3C scale stores");
#else
    return 77;
#endif
    std::printf("deployment arithmetic: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
#else
// This instruction check covers the native dedicated arithmetic arm only.
int main() { return 77; }
#endif
