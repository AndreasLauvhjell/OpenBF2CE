// [TEMP] [CHOSEN, not recovered] Independent dedicated instruction oracles.
#include "../BF2/Physics/StateHistoryArithmetic.h"
#include "../BF2/Physics/CameraStateArithmetic.h"
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
using namespace dice::hfe;
namespace {
unsigned checks,failures,seed=0x8232540;
void check(bool ok,const char* name)
{ ++checks; if (!ok && failures++<10) std::fprintf(stderr,"FAIL %s\n",name); }
bool same(float a,float b)
{ unsigned x,y; std::memcpy(&x,&a,4); std::memcpy(&y,&b,4); return x==y || (std::isnan(a)&&std::isnan(b)); }
#if (defined(__i386__) || defined(__x86_64__)) && DEDICATED && !defined(_MSC_VER)
float sample()
{ seed=seed*1664525u+1013904223u; return (static_cast<int>(seed>>8)-0x800000)*0.0001f; }
// ELF 0823242E..08232446: subtraction then unsigned FILD qword then division.
long double interval(float newest,float oldest,unsigned count)
{
    if (!count) return 0;
    const long long denominator=count; long double result;
    __asm__ volatile("flds %1; fsubs %2; fildq %3; fdivrp; fstpt %0"
        : "=m"(result) : "m"(newest),"m"(oldest),"m"(denominator) : "st","st(1)");
    return result;
}
// ELF 0823C7FC..0823C838: normalization with a live speed product, then truncating FISTP.
unsigned pack(float value,long double speed)
{
    const float half=.5f,maximum=255; long double unit;
    __asm__ volatile("flds %1; fldt %2; fdivrp; fld1; faddp; fmuls %3; fstpt %0"
        : "=m"(unit) : "m"(value),"m"(speed),"m"(half) : "st","st(1)");
    if (unit<0) unit=0; else if (unit>1) unit=1;
    long long result; unsigned short old,truncate;
    __asm__ volatile("fnstcw %0" : "=m"(old)); truncate=old|0xc00;
    __asm__ volatile("fldt %1; fmuls %2; fldcw %3; fistpq %0; fldcw %4"
        : "=m"(result) : "m"(unit),"m"(maximum),"m"(truncate),"m"(old) : "st");
    return static_cast<unsigned>(result);
}
// ELF 0823CDB9..0823CE1B: unsigned quotient spills; only the deadzone tests its float copy.
float unpack(unsigned code,float speed)
{
    const long long q=code,maximum=255; float unit,magnitude,result; long double centre;
    __asm__ volatile("fildq %1; fildq %2; fdivrp; fstps %0"
        : "=m"(unit) : "m"(q),"m"(maximum) : "st","st(1)");
    __asm__ volatile("flds %2; fadd %%st(0); fld1; fsubrp; fsts %0; fstpt %1"
        : "=m"(magnitude),"=m"(centre) : "m"(unit) : "st","st(1)");
    if (std::fabs(magnitude)<=0.0078431377f) centre=0;
    __asm__ volatile("fldt %1; fmuls %2; fstps %0" : "=m"(result) : "m"(centre),"m"(speed) : "st");
    return result;
}
// ELF 0823D20B..0823D26F: each difference and the X/Y/Z squared sum remain live.
long double difference(float a,float b)
{ long double r; __asm__ volatile("flds %1; fsubs %2; fstpt %0" : "=m"(r) : "m"(a),"m"(b) : "st"); return r; }
float interpolate(float first,float second,float time,float lower,float upper)
{
    const long double span=difference(upper,lower),delta=difference(second,first);
    long double fraction=1;
    if (span>1) __asm__ volatile("flds %1; fsubs %2; fldt %3; fdivrp; fstpt %0"
        : "=m"(fraction) : "m"(time),"m"(lower),"m"(span) : "st","st(1)");
    float result;
    __asm__ volatile("fldt %1; fldt %2; fmulp; fadds %3; fstps %0"
        : "=m"(result) : "m"(delta),"m"(fraction),"m"(first) : "st","st(1)");
    return result;
}
// ELF 0823D0E2..0823D166: elapsed spills before the clamp, then live /1000 and product.
float extrapolate(long double time,float newest,unsigned maximum,float position,float speed)
{
    float elapsed;
    __asm__ volatile("fldt %1; fsubs %2; fstps %0" : "=m"(elapsed) : "m"(time),"m"(newest) : "st");
    const long long limit=maximum; long double selected;
    if (elapsed>maximum) selected=limit; else selected=elapsed;
    const float thousand=1000; float result;
    __asm__ volatile("fldt %1; fdivs %2; fmuls %3; fadds %4; fstps %0"
        : "=m"(result) : "m"(selected),"m"(thousand),"m"(speed),"m"(position) : "st");
    return result;
}
#endif
}
int main()
{
#if (defined(__i386__) || defined(__x86_64__)) && DEDICATED && !defined(_MSC_VER)
    const int saved=std::fegetround();
    for (int mode: {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned code=0;code<256;++code)
            for (float speed: {0.0f,-0.0f,1.0f,13.12345f,-7.25f})
                check(same(camera_state_arithmetic::unpack(code,speed),unpack(code,speed)),"0823CDB9 camera decode");
        for (int i=0;i<12000;++i) {
            const float a=sample(),b=sample(),c=sample();
            const unsigned count=seed;
            check(state_history_arithmetic::interval(a,b,count)==interval(a,b,count),"0823242E unsigned history interval");
            const long double speed=difference(a,b);
            if (speed!=0)
                check(camera_state_arithmetic::pack(c,bf2x87::wide(speed))==pack(c,speed),"0823C7FC live camera packing");
            Vec3 result;
            const float lower=100,upper=101.23456f,time=100.789f;
            const bool used=camera_state_arithmetic::interpolate(time,lower,upper,{a,b,c},{b,c,a},10000,result);
            check(used && same(result.x,interpolate(a,b,time,lower,upper))
                && same(result.y,interpolate(b,c,time,lower,upper))
                && same(result.z,interpolate(c,a,time,lower,upper)),"0823D20B live interpolation");
            const long double now=difference(125.01234f,.000001f);
            check(camera_state_arithmetic::extrapolate(bf2x87::wide(now),100,50,{a,b,c},b,c,result)
                && same(result.x,extrapolate(now,100,50,a,b))
                && same(result.z,extrapolate(now,100,50,c,c)),"0823D0E2 elapsed spill and extrapolation");
        }
    }
    std::fesetround(saved);
    const float epsilon=1.1920929e-7f,tiny=std::ldexp(1.0f,-50);
    check(!object_network_arithmetic::unchanged({0,epsilon,0},{0,-tiny,0}),"082326CE live Y difference exceeds epsilon");
    check(object_network_arithmetic::unchanged({epsilon,0,0},{-tiny,0,0}),"082326B0 X difference reloads float spill");
    check(!object_network_arithmetic::unchanged({0,0,std::nanf("")},{0,0,0}),"082326EA unordered is dirty");
    check(state_history_arithmetic::interval(1,0,0)==0,"08232419 empty history");
    check(state_history_arithmetic::integer(std::nanf(""))==std::numeric_limits<int>::min(),"0823262A invalid SSE integer");
    float storage=0;
    state_history_arithmetic::health(storage,-7);
    check(state_history_arithmetic::health(storage)==-7,"0823262E integer health storage");
    Vec3 result;
    check(!camera_state_arithmetic::extrapolate(bf2x87::wide(151),100,50,{0,0,0},1,1,result),"0823D0BC beyond extrapolation gate");
    check(!camera_state_arithmetic::interpolate(1,0,500,{0,0,0},{1,1,1},7,result),"0823D252 interpolation span limit");
#else
    std::fprintf(stderr,"instruction oracle requires native dedicated x86\n"); return 77;
#endif
    std::printf("state history arithmetic: %u checks, %u failures\n",checks,failures);
    return failures?1:0;
}
