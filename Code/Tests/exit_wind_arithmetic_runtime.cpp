// [TEMP] [CHOSEN, not recovered] ELF instruction oracles; no engine services or sockets.
#if DEDICATED && !defined(_MSC_VER)
#include "../BF2/Game/Objects/Game/ExitArithmetic.h"
#include "../BF2/Game/Objects/Game/ContainerArithmetic.h"
#include "../BF2/Game/Objects/WindArithmetic.h"
#include <cstdio>
#include <cstring>
#include <limits>
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
int checks,failures;
void check(bool ok,const char* name)
{ ++checks; if (!ok) { ++failures; std::fprintf(stderr,"FAIL %s\n",name); } }
bool same(float a,float b) { return std::memcmp(&a,&b,4)==0 || (std::isnan(a)&&std::isnan(b)); }
#if defined(__i386__) || defined(__x86_64__)
// ELF 08198CDA..08198D54: FSTS retains start Y for the endpoint addition.
float endY(float direction,float position)
{
    const float quarter=.25f,down=-5; float result;
    __asm__ volatile("flds %1; fmuls %2; fadds %3; fsts %0; fadds %4; fstps %0"
        : "=m"(result) : "m"(direction),"m"(quarter),"m"(position),"m"(down) : "st");
    return result;
}
// ELF 08198AE1..08198B27: live differences; only |sq-1| narrows before comparison.
long double exitSquared(const Vec3& a,const Vec3& b)
{
    long double result;
    __asm__ volatile("flds (%1); fsubs (%2); fmul %%st(0); "
        "flds 4(%1); fsubs 4(%2); fmul %%st(0); faddp; "
        "flds 8(%1); fsubs 8(%2); fmul %%st(0); faddp; fstpt %0"
        : "=m"(result) : "r"(&a),"r"(&b),"m"(*(const float(*)[3])(&a)),"m"(*(const float(*)[3])(&b)) : "st","st(1)");
    return result;
}
// ELF 082B43B7..082B444C: no stores of the difference, squared length, ratio or factor.
float windSpeed(const Vec3& p,const Vec3& c,float falloff,float speed)
{
    long double ratio;
    __asm__ volatile("flds (%1); fsubs (%2); fmul %%st(0); "
        "flds 4(%1); fsubs 4(%2); fmul %%st(0); faddp; "
        "flds 8(%1); fsubs 8(%2); fmul %%st(0); faddp; "
        "flds %3; fmul %%st(0); fdivrp; fstpt %0"
        : "=m"(ratio) : "r"(&c),"r"(&p),"m"(falloff),"m"(*(const float(*)[3])(&c)),"m"(*(const float(*)[3])(&p)) : "st","st(1)");
    if (!(1>ratio)) ratio=1;
    long double factor; float result;
    __asm__ volatile("fldt %1; fld1; fsubp; fstpt %0" : "=m"(factor) : "m"(ratio) : "st","st(1)");
    __asm__ volatile("fldt %1; fmuls %2; fstps %0" : "=m"(result) : "m"(factor),"m"(speed) : "st");
    return result;
}
unsigned randomState=0x28959410u;
float sample()
{
    randomState=randomState*1664525u+1013904223u;
    const unsigned raw=(randomState&0x807fffffu)|((116+(randomState>>24)%22)<<23);
    float result; std::memcpy(&result,&raw,4); return result;
}
#endif
}
int main()
{
#if defined(__i386__) || defined(__x86_64__)
    for (int i=0;i<4000;++i) {
        const Vec3 p{sample(),sample(),sample()},c{sample(),sample(),sample()};
        const float falloff=sample(),speed=sample();
        const auto factor=wind_arithmetic::attenuation(p,c,falloff);
        check(same(bf2x87::store(bf2x87::mul(factor,bf2x87::wide(speed))),windSpeed(p,c,falloff,speed)),"082B444C wind speed");
        const auto delta=wind_arithmetic::difference(p,c);
        check(wind_arithmetic::squared(delta)==exitSquared(p,c),"08198B09 live squared differences");
        Vec3 start,end;
        exit_arithmetic::supportRay(p,c,start,end);
        check(same(end.y,endY(c.y,p.y)),"08198D54 support endpoint");
    }
    const float nan=std::numeric_limits<float>::quiet_NaN();
    check(exit_arithmetic::parachuteTrigger(8,bf2x87::wide(0.000000000931322574615478515625f),-1,8)==2,"08195594 live clearance below eight");
    check(exit_arithmetic::parachuteTrigger(8,bf2x87::wide(nan),-1,8)==1,"08195598 unordered clearance selects one");
    check(exit_arithmetic::parachuteTrigger(8,bf2x87::wide(nan),1,8)==4,"0819558B timer wins");
    check(exit_arithmetic::parachuteTrigger(8,bf2x87::wide(0),nan,8)==1,"08195587 unordered timer continues");
    Vec3 start,end;
    exit_arithmetic::supportRay({0,5,0},{0,0.0000002384185791015625f,0},start,end);
    check(start.y==5 && end.y==0.000000059604644775390625f,"08198D29 endpoint consumes unrounded start");
    float force=nan; container_arithmetic::addForce(force,1);
    check(std::isnan(force),"081D6D0F unordered force is preserved");
    force=29; container_arithmetic::addForce(force,2); check(force==30,"081D6D13 high force clamp");
    force=-29; container_arithmetic::addForce(force,-2); check(force==-30,"081D6D24 low force clamp");
    check(std::isnan(container_arithmetic::throttle(nan)),"081D337F unordered throttle is preserved");
    check(wind_arithmetic::factor(bf2x87::wide(nan))==bf2x87::wide(0),"082B443A unordered attenuation is one");
    check(!container_arithmetic::withinRadius({3,4,0},{0,0,0},5),"0817E744 equal radius refuses dismount");
    check(container_arithmetic::withinRadius({3,4,0},{0,0,0},std::nextafter(5.0f,6.0f)),"0817E744 larger live radius accepts dismount");
    check(!container_arithmetic::withinRadius({nan,4,0},{0,0,0},6),"0817E744 unordered distance refuses dismount");
    check(!container_arithmetic::withinRadius({3,4,0},{0,0,0},nan),"0817E744 unordered radius refuses dismount");
#else
    return 77;
#endif
    std::printf("exit and wind arithmetic: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
#else
// This instruction check covers the native dedicated arithmetic arm only.
int main() { return 77; }
#endif
