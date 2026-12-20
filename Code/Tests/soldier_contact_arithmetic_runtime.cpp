// [TEMP] [CHOSEN, not recovered] Instruction oracles without engine services.
#include "../BF2/Physics/SoldierContactArithmetic.h"
#include "../BF2/Physics/SoldierAnimationArithmetic.h"
#include "../BF2/Physics/SoldierInputArithmetic.h"
#include "../BF2/Physics/RotationSerializationArithmetic.h"
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <limits>
using namespace dice::hfe;
#if DEDICATED && !defined(_MSC_VER)
using namespace dice::hfe::world;
#endif
namespace {
int checks,failures;
unsigned bits(float f) { unsigned b; std::memcpy(&b,&f,4); return b; }
void check(bool ok,const char* name)
{ ++checks; if (!ok) { if (failures<10) std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
bool same(float a,float b) { return bits(a)==bits(b) || (std::isnan(a)&&std::isnan(b)); }
#if defined(__i386__) || defined(__x86_64__)
// ELF 08377E08..08377E2D / 0837B4FE..0837B525: CVTSI2SS then x87.
float height(float position,int index,float step,float base)
{
    float converted,result;
    __asm__ volatile("cvtsi2ss %1, %%xmm0; movss %%xmm0, %0"
        : "=m"(converted) : "m"(index) : "xmm0");
    __asm__ volatile("flds %2; fmuls %3; fadds %4; fadds %1; fstps %0"
        : "=m"(result) : "m"(position),"m"(converted),"m"(step),"m"(base) : "st");
    return result;
}
// ELF 08377F1C..08377F35 / 08377F45..08377F68; no squared-lane stores.
long double squared(const Vec3& v)
{
    long double result;
    __asm__ volatile("flds (%1); fmul %%st(0); flds 4(%1); fmul %%st(0); faddp; "
        "flds 8(%1); fmul %%st(0); faddp; fstpt %0" : "=m"(result) : "r"(&v),"m"(*(const float(*)[3])(&v)) : "st","st(1)");
    return result;
}
// ELF 0819CC7C..0819CCD8: finite-root path, with only the final result narrowed.
float finiteObstruction(const Vec3& v)
{
    const float threshold=0.1f,divisor=30.0f;
    float result;
    __asm__ volatile("flds (%1); fmul %%st(0); flds 4(%1); fmul %%st(0); faddp; "
        "flds 8(%1); fmul %%st(0); faddp; fsqrt; fabs; fldz; fxch; fsubs %2; "
        "fucomi %%st(1); fcmovbe %%st(1), %%st; fstp %%st(1); fld1; fxch; fdivs %3; "
        "fucomi %%st(1); fcmovnbe %%st(1), %%st; fstp %%st(1); fstps %0"
        : "=m"(result) : "r"(&v),"m"(threshold),"m"(divisor),"m"(v) : "st","st(1)","cc");
    return result;
}
// ELF 08378D76..08378DDA: the float end copy is not reloaded for subtraction.
void sweep(float sample,float extension,float travel,float& start,float& direction)
{
    __asm__ volatile("flds %2; fsubs %3; fsts %0; fld %%st(0); fadds %4; fsubp; fstps %1"
        : "=m"(start),"=m"(direction) : "m"(sample),"m"(extension),"m"(travel) : "st","st(1)");
}
// ELF 08379941..08379A08 / 08379A16..08379A93: no product or partial-sum reloads.
long double affine(const float* m,const Vec3& p,int lane)
{
    long double result;
    if (lane==0) {
        __asm__ volatile("flds 16(%1); fmuls 4(%2); flds (%1); fmuls (%2); faddp; "
            "flds 32(%1); fmuls 8(%2); faddp; fadds 48(%1); fstpt %0"
            : "=m"(result) : "r"(m),"r"(&p),"m"(*(const float(*)[16])(m)),"m"(*(const float(*)[3])(&p)) : "st","st(1)");
    } else if (lane==1) {
        __asm__ volatile("flds 36(%1); fmuls 8(%2); flds 20(%1); fmuls 4(%2); "
            "flds 4(%1); fmuls (%2); faddp; faddp; fadds 52(%1); fstpt %0"
            : "=m"(result) : "r"(m),"r"(&p),"m"(*(const float(*)[16])(m)),"m"(*(const float(*)[3])(&p)) : "st","st(1)","st(2)");
    } else {
        __asm__ volatile("flds 8(%2); fmuls 40(%1); flds 4(%2); fmuls 24(%1); "
            "flds (%2); fmuls 8(%1); faddp; faddp; fadds 56(%1); fstpt %0"
            : "=m"(result) : "r"(m),"r"(&p),"m"(*(const float(*)[16])(m)),"m"(*(const float(*)[3])(&p)) : "st","st(1)","st(2)");
    }
    return result;
}
// ELF 081AAB00..081AAB73 and 081AAB76..081AABFD.
float blend(long double target,float previous,float dt,float rate)
{
    float result;
    __asm__ volatile("fldt %1; fsubs %2; flds %3; fmuls %4; fmulp; fadds %2; fstps %0"
        : "=m"(result) : "m"(target),"m"(previous),"m"(dt),"m"(rate) : "st","st(1)");
    return result;
}
// ELF 081B74C1..081B74E4: the branch uses the live dot, without a binary32 spill.
bool front(const float* a,const Vec3& b)
{
    unsigned char result;
    __asm__ volatile("flds 4(%1); fmuls 4(%2); flds (%1); fmuls (%2); faddp; "
        "flds 8(%1); fmuls 8(%2); faddp; fldz; fucomip %%st(1); fstp %%st(0); seta %0"
        : "=qm"(result) : "r"(a),"r"(&b),"m"(*(const float(*)[3])(a)),"m"(*(const float(*)[3])(&b)) : "st","cc","st(1)");
    return result;
}
// ELF 0819DF64..0819DF97: a single ratio stays live through averaging after the first.
float ammoAverage(float current,float maximum,float running,bool first)
{
    const float half=0.5f;
    float result;
    if (first) {
        __asm__ volatile("flds %1; fdivs %2; fstps %0"
            : "=m"(result) : "m"(current),"m"(maximum) : "st");
    } else {
        __asm__ volatile("flds %1; fdivs %2; fadds %3; fmuls %4; fstps %0"
            : "=m"(result) : "m"(current),"m"(maximum),"m"(running),"m"(half) : "st");
    }
    return result;
}
// ELF 0819E687..0819E69F: FST's copy is published but the test keeps the register.
bool snap(float position,float extent,float& hit)
{
    unsigned char result;
    __asm__ volatile("flds %2; fadds %0; fsts %0; fsubrs %3; fabs; fld1; "
        "fucomip %%st(1); fstp %%st(0); seta %1"
        : "+m"(hit),"=qm"(result) : "m"(extent),"m"(position) : "st","cc","st(1)");
    return result;
}
// ELF 0819E239..0819E2E9 / 0819E360..0819E414.
float unmanned(float draw,float bound,float direction,bool major)
{
    const float inverse=0.000000059604645f;
    float result;
    if (major) {
        __asm__ volatile("fld1; fsubs %2; flds %4; fmuls %1; fmulp; fadds %2; fmuls %3; fstps %0"
            : "=m"(result) : "m"(draw),"m"(bound),"m"(direction),"m"(inverse) : "st","st(1)");
    } else {
        __asm__ volatile("flds %2; fchs; flds %2; fsub %%st(1); flds %3; fmuls %1; "
            "fmulp; faddp; fstps %0"
            : "=m"(result) : "m"(draw),"m"(bound),"m"(inverse) : "st","st(1)","st(2)");
    }
    return result;
}
std::uint32_t seed=0x19e548a1;
// ELF 0819CEB0..0819CEC3: compare zero against the live subtraction before FSTP.
bool timeout(float& value,float dt)
{
    unsigned char result;
    __asm__ volatile("flds %0; fsubs %2; fldz; fucomip %%st(1); fstps %0; setae %1"
        : "+m"(value),"=qm"(result) : "m"(dt) : "st","cc","st(1)");
    return result;
}
// ELF 081AD04B..081AD07B: truncate the live thirty-times-seconds product to int64.
std::int32_t delay(float seconds)
{
    unsigned short oldControl,control;
    std::int64_t ticks;
    const float thirty=30;
    __asm__ volatile("fnstcw %0" : "=m"(oldControl));
    control=oldControl|0xc00;
    __asm__ volatile("flds %2; fmuls %3; fldcw %4; fistpq %0; fldcw %1"
        : "=m"(ticks) : "m"(oldControl),"m"(seconds),"m"(thirty),"m"(control) : "st");
    std::uint32_t low=static_cast<std::uint32_t>(ticks);
    std::int32_t result; std::memcpy(&result,&low,4); return result;
}
// ELF 081ED5B9..081ED5F1: two live absolute differences, then an unordered-inclusive JB.
bool regulator(float x,float y)
{
    unsigned char result;
    const float epsilon=0.00000011920929f;
    __asm__ volatile("fldz; fsubrs %1; fabs; fldz; fsubrs %2; fabs; faddp; flds %3; "
        "fucomip %%st(1); fstp %%st(0); setb %0"
        : "=qm"(result) : "m"(x),"m"(y),"m"(epsilon) : "st","cc","st(1)");
    return result;
}
// ELF 081B4D88..081B4DC8: keep midpoint, offset and span at x87 width through the ratio.
float rotation(float current,float low,float high,float sum)
{
    const float half=0.5f,divisor=180;
    long double mid,offset,span;
    float result;
    if (std::fabs(low)>0.001f||std::fabs(high)>0.001f) {
        __asm__ volatile("flds %2; fsubs %1; fmuls %3; fadds %1; fstpt %0"
            : "=m"(mid) : "m"(low),"m"(high),"m"(half) : "st");
        __asm__ volatile("flds %1; fldt %2; fsubrp; fstpt %0"
            : "=m"(offset) : "m"(current),"m"(mid) : "st","st(1)");
        if (offset<0) {
            __asm__ volatile("fldt %1; fsubs %2; fabs; fstpt %0"
                : "=m"(span) : "m"(mid),"m"(low) : "st");
        } else {
            __asm__ volatile("flds %1; fldt %2; fsubrp; fabs; fstpt %0"
                : "=m"(span) : "m"(high),"m"(mid) : "st","st(1)");
        }
        __asm__ volatile("fldt %1; fldt %2; fdivrp; fadds %3; fstps %0"
            : "=m"(result) : "m"(offset),"m"(span),"m"(sum) : "st","st(1)");
    } else {
        __asm__ volatile("flds %1; fdivs %2; fadds %3; fstps %0"
            : "=m"(result) : "m"(current),"m"(divisor),"m"(sum) : "st");
    }
    return result;
}
float sample()
{
    seed=seed*1664525u+1013904223u;
    const std::uint32_t raw=(seed&0x807fffffu)|(((seed>>24)%200u+20u)<<23);
    float f; std::memcpy(&f,&raw,4); return f;
}
#endif
}
int main()
{
#if (defined(__i386__) || defined(__x86_64__)) && DEDICATED && !defined(_MSC_VER)
    std::fesetround(FE_TONEAREST);
    namespace arithmetic=soldier_contact_arithmetic;
    for (int i=0;i<6000;++i) {
        const Vec3 v{sample(),sample(),sample()};
        const float step=sample(),base=sample();
        const int index=i%2 ? i : 16777217+i;
        check(same(arithmetic::sampleHeight(v.x,index,step,base),height(v.x,index,step,base)),"sample height");
        check(arithmetic::squaredXYZ(arithmetic::load(v))==bf2x87::wide(squared(v)),"live speed square");
        Vec3 start,direction;
        arithmetic::sweep(v,{step,step,step},{base,base,base},start,direction);
        float expectedStart,expectedDirection;
        sweep(v.x,step,base,expectedStart,expectedDirection);
        check(same(start.x,expectedStart)&&same(direction.x,expectedDirection),"sweep endpoint difference");
        float matrix[16]; for (float& value:matrix) value=sample();
        const auto transformed=arithmetic::transformed(matrix,v);
        const long double expected[3]={affine(matrix,v,0),affine(matrix,v,1),affine(matrix,v,2)};
        check(transformed.x==expected[0]&&transformed.y==expected[1]&&transformed.z==expected[2],"live affine point");
        const auto factor=bf2x87::mul(bf2x87::wide(step),bf2x87::wide(base));
        check(same(soldier_animation_arithmetic::blend(transformed.x,v.y,factor),
                   blend(expected[0],v.y,step,base)),"live man-down blend");
        check(soldier_animation_arithmetic::hitFromFront(matrix,v)==front(matrix,v),"flinch direction");
        check(same(soldier_input_arithmetic::ammoAverage(v.x,v.y,step,i%2),
                   ammoAverage(v.x,v.y,step,i%2)),"ammo ratio average");
        float actualHit=base,expectedHit=base;
        const bool actualSnap=soldier_input_arithmetic::snapWheel(v.x,step,actualHit);
        const bool expectedSnap=snap(v.x,step,expectedHit);
        check(actualSnap==expectedSnap&&same(actualHit,expectedHit),"wheel stored correction and live test");
        const float draw=static_cast<float>(2+(i*1327)%16777216);
        check(same(soldier_input_arithmetic::unmannedAxis(draw,base,-1,i%2),
                   unmanned(draw,base,-1,i%2)),"unmanned random association");
        float actualTime=v.x,expectedTime=v.x;
        const bool expired=soldier_input_arithmetic::timeoutExpired(actualTime,step);
        const bool expectedExpired=timeout(expectedTime,step);
        check(expired==expectedExpired&&same(actualTime,expectedTime),"live timeout comparison");
        check(soldier_input_arithmetic::manDownDelay(base)==delay(base),"man-down integer conversion");
        check(rotation_serialization_arithmetic::pair(v.x,v.y)==regulator(v.x,v.y),"regulator serialization gate");
        check(same(soldier_animation_arithmetic::accumulatedRotation(v.x,step,base,v.y),
                   rotation(v.x,step,base,v.y)),"live normalized rotation");
    }
    // ELF 08377E08 uses CVTSI2SS (MXCSR); its x87 tail and 0819E687 stores use the
    // x87 control word. Both use nearest here; 081AD069 selects truncation for FISTP.
    std::fenv_t savedEnvironment;
    std::fegetenv(&savedEnvironment);
    const int modes[1]={FE_TONEAREST};
    const unsigned sseModes[1]={0};
    volatile int largeIndex=16777217;
    volatile float current=1.234567f,maximum=3.123456f,running=0.7654321f;
    for (int i=0;i<1;++i) {
        std::fesetround(modes[i]);
        unsigned csr;
        __asm__ volatile("stmxcsr %0" : "=m"(csr));
        csr=(csr&~0x6000u)|sseModes[i];
        __asm__ volatile("ldmxcsr %0" : : "m"(csr));
        check(same(arithmetic::sampleHeight(current,largeIndex,0.03125f,running),
                   height(current,largeIndex,0.03125f,running)),"independent sample rounding");
        check(same(soldier_input_arithmetic::ammoAverage(current,maximum,running,false),
                   ammoAverage(current,maximum,running,false)),"average rounding mode");
        float actual=running,expected=running;
        const bool actualSnap=soldier_input_arithmetic::snapWheel(current,maximum,actual);
        const bool expectedSnap=snap(current,maximum,expected);
        check(actualSnap==expectedSnap&&same(actual,expected),"wheel store rounding mode");
        check(soldier_input_arithmetic::manDownDelay(maximum)==delay(maximum),"spawn conversion truncation mode");
    }
    std::fesetenv(&savedEnvironment);
    // ELF 08378C20..08378C59 admits unordered into the normalization path.
    const auto nan=std::numeric_limits<float>::quiet_NaN();
    const auto direction=arithmetic::travelDirection({nan,0,0});
    check(std::isnan(direction.x)&&std::isnan(direction.y)&&std::isnan(direction.z),"unordered normalization");
    const auto zero=arithmetic::travelDirection({0,0,0});
    check(zero.x==0&&zero.y==0&&zero.z==0,"zero normalization");
    check(!soldier_animation_arithmetic::hitFromFront(&zero.x,{nan,0,0}),"unordered flinch is back");
    // ELF 081B4D18 JB includes unordered, while the ratio propagates it.
    check(soldier_animation_arithmetic::driven(nan),"unordered driven axis");
    check(std::isnan(soldier_animation_arithmetic::accumulatedRotation(nan,-1,1,0)),"unordered rotation ratio");
    // ELF 0819E02F..0819E05D: invalid CVTTSS2SI is 0x80000000, then unsigned addition wraps.
    check(soldier_input_arithmetic::deadline(3,nan)==0x80000003u,"invalid unmanned deadline");
    check(soldier_input_arithmetic::majorAxis(2)==1&&soldier_input_arithmetic::majorAxis(16777216)==2,"ceil axis endpoints");
    // ELF 0819DF99..0819DFD2: NaN reaches FLOOR, a float store and CVTTSS2SI.
    check(soldier_input_arithmetic::ammoGauge(nan)==(std::numeric_limits<int>::min)(),"unordered ammo gauge");
    float remaining=1;
    check(!soldier_input_arithmetic::timeoutExpired(remaining,nan)&&std::isnan(remaining),"unordered timeout continues");
    check(soldier_input_arithmetic::listenerObstruction({nan,0,0})==0,"unordered sound obstruction clamps to zero");
    const Vec3 obstructionVelocity{0.001f,0.001f,0.1f};
    check(bits(finiteObstruction(obstructionVelocity))==0x34B2F2B3u,
          "ELF obstruction oracle retains the root");
    check(same(soldier_input_arithmetic::listenerObstruction(obstructionVelocity),
               finiteObstruction(obstructionVelocity)),"sound obstruction live intermediates");
    check(soldier_input_arithmetic::manDownDeadline(-1,0)==-1&&
          soldier_input_arithmetic::manDownDeadline(2,0xffffffffu)==1,"integer spawn deadline wrap");
    check(rotation_serialization_arithmetic::scalar(nan)&&rotation_serialization_arithmetic::pair(nan,0),"unordered script values emitted");
#else
    std::fprintf(stderr,"native x87 instruction oracle required\n");
    return 77;
#endif
    std::printf("soldier contact arithmetic: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
