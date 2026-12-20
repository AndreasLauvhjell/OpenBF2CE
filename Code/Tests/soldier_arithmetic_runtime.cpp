// [TEMP] [CHOSEN, not recovered] Numeric instruction oracles; no game services.
#include "../BF2/Physics/SoldierArithmetic.h"
#include "../BF2/Physics/RotationLimitArithmetic.h"
#include <cstdio>
#include <cstring>
#include <limits>
#if !defined(_MSC_VER)
using namespace dice::hfe;
using namespace dice::hfe::world;
namespace {
int failures,checks;
unsigned bits(float value) { unsigned result; std::memcpy(&result,&value,4); return result; }
void check(bool value,const char* name)
{
    ++checks;
    if (!value) { if (failures<12) std::fprintf(stderr,"FAIL %s\n",name); ++failures; }
}
bool same(float a,float b) { return bits(a)==bits(b) || (std::isnan(a)&&std::isnan(b)); }
#if defined(__i386__) || defined(__x86_64__)
// ELF 08375A19..08375A93: signed CVTSI2SS, live mean numerator and reciprocal.
float mean(float previous,float value,int count)
{
    float n,next,result; unsigned raw=static_cast<unsigned>(count)+1u;
    int nextCount; std::memcpy(&nextCount,&raw,4);
    __asm__ volatile("cvtsi2ss %2, %%xmm0; movss %%xmm0, %0; cvtsi2ss %3, %%xmm0; movss %%xmm0, %1"
        : "=m"(n),"=m"(next) : "m"(count),"m"(nextCount) : "xmm0");
    __asm__ volatile("flds %1; fmuls %3; fadds %2; fld1; fdivs %4; fmulp; fstps %0"
        : "=m"(result) : "m"(previous),"m"(value),"m"(n),"m"(next) : "st","st(1)");
    return result;
}
// ELF 083767EE..08376847, including the retained difference after FST copies.
float interpolate(float older,float newer,float blend)
{
    float result;
    __asm__ volatile("flds %2; fsubs %1; fmuls %3; fadds %1; fstps %0"
        : "=m"(result) : "m"(older),"m"(newer),"m"(blend) : "st");
    return result;
}
// ELF 083784BE..083784E0; no store of the doubled radius or difference.
float heightStep(float height,float radius,int count)
{
    float denominator,result; --count;
    __asm__ volatile("cvtsi2ss %1, %%xmm0; movss %%xmm0, %0" : "=m"(denominator) : "m"(count) : "xmm0");
    __asm__ volatile("flds %2; fadd %%st(0); fsubrs %1; fdivs %3; fstps %0"
        : "=m"(result) : "m"(height),"m"(radius),"m"(denominator) : "st");
    return result;
}
// ELF 081AA1B0..081AA1D8; also the input smoothing chain 081AEA8B..081AEAFB.
float camera(float delta,float modifier,float factor,float angle)
{
    float result;
    __asm__ volatile("flds %1; fmuls %2; fmuls %3; fadds %4; fstps %0"
        : "=m"(result) : "m"(delta),"m"(modifier),"m"(factor),"m"(angle) : "st");
    return result;
}
float smooth(float input,float current,float rate)
{
    float result;
    __asm__ volatile("flds %1; fsubs %2; fmuls %3; fadds %2; fstps %0"
        : "=m"(result) : "m"(input),"m"(current),"m"(rate) : "st");
    return result;
}
// ELF 081B73EF..081B7415: FILD unsigned-as-int64, then float saved tick.
float landed(unsigned tick,float delay)
{
    const long long loaded=tick; const float thirty=30;
    float saved,result;
    __asm__ volatile("fildll %1; fstps %0" : "=m"(saved) : "m"(loaded) : "st");
    __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0"
        : "=m"(result) : "m"(thirty),"m"(delay),"m"(saved) : "st");
    return result;
}
// ELF 081B3CD6..081B3D34, including shared ordered/unordered clamp branches.
float spring(float stiffness,float displacement,float dt,float minimum)
{
    const float positive=0.0001f,negative=-0.0001f;
    __asm__ volatile("fldz; flds %3; flds %0; fld %%st(0); fmul %%st(1); fmuls %1; fmuls %2; "
        "fxch %%st(2); fucomi %%st(2); fcmovbe %%st(2), %%st; fstp %%st(2); "
        "fucomi %%st(2); jbe 2f; flds %4; fxch %%st(2); fsubrp; "
        "fsts %0; fxch %%st(1); fucomip %%st(1); fstp %%st(0); jb 1f; fstps %0; jmp 4f; "
        "1: fstp %%st(0); jmp 4f; "
        "2: fxch %%st(2); fucomi %%st(2); jbe 3f; fxch %%st(2); faddp; flds %5; fxch %%st(1); "
        "fsts %0; fucomip %%st(1); fstp %%st(0); jb 1b; fstps %0; jmp 4f; "
        "3: fstp %%st(0); fstp %%st(0); jmp 1b; 4:"
        : "+m"(displacement) : "m"(stiffness),"m"(dt),"m"(minimum),"m"(positive),"m"(negative) : "st","cc","st(1)","st(2)","st(3)");
    return displacement;
}
// ELF 081E9D57..081E9D7D and 081EC590..081EC5B6.
long double squared(const Vec3& value)
{
    long double result;
    __asm__ volatile("flds (%1); fmul %%st(0); flds 4(%1); fmul %%st(0); faddp; "
        "flds 8(%1); fmul %%st(0); faddp; fstpt %0" : "=m"(result) : "r"(&value),"m"(*(const float(*)[3])(&value)) : "st","st(1)");
    return result;
}
// ELF 081EB18D..081EB1B7, with all three partial stores.
float storedDot(const Vec3& a,const Vec3& b)
{
    float result;
    __asm__ volatile("flds (%1); fmuls (%2); fstps %0; flds 4(%1); fmuls 4(%2); fadds %0; fstps %0; "
        "flds 8(%1); fmuls 8(%2); fadds %0; fstps %0" : "=m"(result) : "r"(&a),"r"(&b),"m"(*(const float(*)[3])(&a)),"m"(*(const float(*)[3])(&b)) : "st");
    return result;
}
// ELF 081EBBB0..081EBBBD (clipping follows on the live value).
long double regulation(float acceleration,float perSecond,float speed,float scale)
{
    long double result;
    __asm__ volatile("flds %1; fmuls %2; fadds %3; fmuls %4; fstpt %0"
        : "=m"(result) : "m"(acceleration),"m"(perSecond),"m"(speed),"m"(scale) : "st");
    return result;
}
// ELF 0837A984..0837A9DD. FSTS static coefficient and both numerators.
float cap(float friction,float normal,bool kinetic)
{
    float result,coefficient,numerator; long double n5;
    const float c=kinetic?4.8000002f:7.1999998f,g=9.8199997f,thirty=30;
    __asm__ volatile("flds %1; fld %%st(0); fmul %%st(1); fmul %%st(0); fmulp; fstpt %0"
        : "=m"(n5) : "m"(normal) : "st","st(1)");
    if (kinetic) {
        __asm__ volatile("flds %1; fmuls %2; fmuls %3; fldt %4; fmulp; fstps %0"
            : "=m"(numerator) : "m"(friction),"m"(c),"m"(g),"m"(n5) : "st","st(1)");
    } else {
        __asm__ volatile("flds %1; fmuls %2; fstps %0" : "=m"(coefficient) : "m"(friction),"m"(c) : "st");
        __asm__ volatile("flds %1; fmuls %2; fldt %3; fmulp; fstps %0"
            : "=m"(numerator) : "m"(coefficient),"m"(g),"m"(n5) : "st","st(1)");
    }
    __asm__ volatile("flds %1; fdivs %2; fstps %0" : "=m"(result) : "m"(numerator),"m"(thirty) : "st");
    return result;
}
unsigned randomState=0x32df7a1u;
// ELF 081AE9EB..081AE9FE: save progress only after using its live value in the product.
long double pose(float target,float from,float progress,float dt,float duration,float& saved)
{
    long double result;
    __asm__ volatile("flds %4; fadds %5; flds %2; fsubs %3; fmul %%st(1); fxch %%st(1); "
        "fstps %0; fdivs %6; fadds %3; fstpt %1"
        : "=m"(saved),"=m"(result) : "m"(target),"m"(from),"m"(progress),"m"(dt),"m"(duration) : "st","st(1)");
    return result;
}
// ELF 081AEB27..081AEB7B: two live products, one final store per lane.
float direction(float a,float b,float c,float d)
{
    float result;
    __asm__ volatile("flds %1; fmuls %2; flds %3; fmuls %4; faddp; fstps %0"
        : "=m"(result) : "m"(a),"m"(b),"m"(c),"m"(d) : "st","st(1)");
    return result;
}
// ELF 081EB422..081EB48F: unspilled absolute sums drive the sleep threshold.
long double coasting(const Vec3& continuous,const Vec3& speed)
{
    long double result;
    __asm__ volatile("flds (%1); fabs; flds (%2); fabs; faddp; fmul %%st(0); "
        "flds 4(%2); fabs; flds 4(%1); fabs; faddp; fmul %%st(0); faddp; "
        "flds 8(%1); fabs; flds 8(%2); fabs; faddp; fmul %%st(0); faddp; fstpt %0"
        : "=m"(result) : "r"(&continuous),"r"(&speed),"m"(*(const float(*)[3])(&continuous)),"m"(*(const float(*)[3])(&speed)) : "st","st(1)","st(2)");
    return result;
}
// ELF 081AF4B1..081AF52B: live affine transform, then component stores.
float affine(const float* m,const Vec3& p)
{
    float result;
    __asm__ volatile("flds 16(%1); fmuls 4(%2); flds (%1); fmuls (%2); faddp; "
        "flds 32(%1); fmuls 8(%2); faddp; fadds 48(%1); fstps %0"
        : "=m"(result) : "r"(m),"r"(&p),"m"(*(const float(*)[13])(m)),"m"(*(const float(*)[3])(&p)) : "st","st(1)");
    return result;
}
// ELF 081AF8E0..081AF910: clip the live ratio before the double library call.
int ammo(float current,float maximum)
{
    const float fifteen=15; long double ratio;
    __asm__ volatile("flds %1; fdivs %2; fmuls %3; fstpt %0"
        : "=m"(ratio) : "m"(current),"m"(maximum),"m"(fifteen) : "st");
    if (!(maximum>=1)) return 0;
    if (0>ratio) ratio=0; else if (!(15>ratio)) ratio=15;
    const double argument=static_cast<double>(ratio);
    const float result=static_cast<float>(::floor(argument));
    int integer;
    __asm__ volatile("cvttss2si %1, %0" : "=r"(integer) : "m"(result));
    return integer;
}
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
    std::fesetround(FE_TONEAREST);
    for (int i=0;i<4000;++i) {
        const Vec3 a{sample(),sample(),sample()},b{sample(),sample(),sample()};
        const float value=sample(),factor=sample(); const int count=i%31;
        const Vec3 m=soldier_arithmetic::frictionMean(a,b,count);
        check(same(m.x,mean(a.x,b.x,count))&&same(m.y,mean(a.y,b.y,count))&&same(m.z,mean(a.z,b.z,count)),"08375A19 mean");
        check(same(soldier_arithmetic::interpolate(a.x,b.x,value),interpolate(a.x,b.x,value)),"083767EE interpolation");
        check(same(soldier_arithmetic::heightStep(a.x,bf2x87::wide(value),3),heightStep(a.x,value,3)),"083784BE height");
        check(same(soldier_arithmetic::cameraAngle(a.x,b.x,value,factor),camera(a.x,b.x,value,factor)),"081AA1B0 angles");
        check(same(bf2x87::store(soldier_arithmetic::smoothedInput(a.x,b.x,value)),smooth(a.x,b.x,value)),"081AEA8B smoothing");
        check(same(soldier_arithmetic::landedThreshold(randomState,value),landed(randomState,value)),"081B73EF unsigned tick");
        check(same(soldier_arithmetic::spring(value,a.x,b.x,0.01f),spring(value,a.x,b.x,0.01f)),"081B3CD6 spring");
        check(rotation_arithmetic::squared(a)==squared(a),"081E9D57 length squared");
        check(same(rotation_arithmetic::storedDot(&a.x,&b.x),storedDot(a,b)),"081EB18D stored dot");
        long double r=regulation(a.x,b.x,value,factor);
        if (-1>r) r=-1; if (r>1) r=1;
        check(same(rotation_arithmetic::regulated(a.x,b.x,value,factor),static_cast<float>(r)),"081EBBB0 regulation");
        check(same(soldier_arithmetic::frictionCap(value,a.x,false),cap(value,a.x,false)),"0837A984 static cap");
        check(same(soldier_arithmetic::frictionCap(value,a.x,true),cap(value,a.x,true)),"0837A984 kinetic cap");
        float saved,expectedSaved;
        const auto blended=soldier_arithmetic::poseSpeed(a.x,b.x,bf2x87::add(bf2x87::wide(a.y),bf2x87::wide(b.y)),value,saved);
        const long double expectedBlend=pose(a.x,b.x,a.y,b.y,value,expectedSaved);
        check(blended==expectedBlend && same(saved,expectedSaved),"081AE9EB pose speed");
        const Vec3 combined=soldier_arithmetic::direction(a,value,b,factor);
        check(same(combined.x,direction(a.x,value,b.x,factor)) && same(combined.y,direction(a.y,value,b.y,factor))
            &&same(combined.z,direction(a.z,value,b.z,factor)),"081AEB27 direction");
        check(rotation_arithmetic::coastingSquared(a,b)==coasting(a,b),"081EB422 coasting");
        const float matrix[16]={a.x,b.x,value,0,a.y,b.y,factor,0,a.z,b.z,a.x,0,value,factor,b.x,1};
        const Vec3 transformed=soldier_arithmetic::skeletonPoint(matrix,b);
        check(same(transformed.x,affine(matrix,b))&&same(transformed.y,affine(matrix+1,b))
            &&same(transformed.z,affine(matrix+2,b)),"081AF4B1 skeleton point");
        check(soldier_arithmetic::ammoGauge(a.x,std::fabs(value)+1)==ammo(a.x,std::fabs(value)+1),"081AF8E0 ammo gauge");
    }
    // ELF 081B73F1/081B73F7 follows x87 rounding; 08375A06 and 083784C9
    // use CVTSI2SS and follow MXCSR. Both units use nearest rounding here.
    std::fenv_t savedEnvironment;
    std::fegetenv(&savedEnvironment);
    const int modes[1]={FE_TONEAREST};
    volatile unsigned tick=16777217u;
    volatile int contactCount=16777217,probeCount=16777218;
    for (int i=0;i<1;++i) {
        std::fesetround(modes[i]);
        unsigned csr;
        __asm__ volatile("stmxcsr %0" : "=m"(csr));
        csr=(csr&~0x6000u)|0u;
        __asm__ volatile("ldmxcsr %0" : : "m"(csr));
        check(same(soldier_arithmetic::landedThreshold(tick,0),landed(tick,0)),"081B73F7 x87 tick rounding");
        const Vec3 average=soldier_arithmetic::frictionMean(Vec3{1,1,1},Vec3{1,1,1},contactCount);
        check(same(average.x,mean(1,1,contactCount)),"08375A06 MXCSR count rounding");
        check(same(soldier_arithmetic::heightStep(1,bf2x87::wide(0),probeCount),heightStep(1,0,probeCount)),"083784C9 MXCSR probe rounding");
    }
    std::fesetenv(&savedEnvironment);
    const float nan=std::numeric_limits<float>::quiet_NaN();
    check(soldier_arithmetic::ammoGauge(nan,1)==15 && soldier_arithmetic::ammoGauge(1,nan)==0,"081AF8D7/081AF8FC unordered ammo");
    check(soldier_arithmetic::canGoProne(0.25f,1,1.1f,bf2x87::wide(nan),0,0),"081AF768 unordered water accepted");
    check(!soldier_arithmetic::canGoProne(0.25f,1,1.1f,bf2x87::wide(0),nan,0),"081AF77D unordered first timer rejected");
    check(!soldier_arithmetic::canGoProne(0.25f,1,1.1f,bf2x87::wide(0),0,nan),"081AF790 unordered last timer rejected");
    check(same(soldier_arithmetic::spring(nan,1,1,0),spring(nan,1,1,0)),"081B3CED unordered spring step");
    Vec3 demand{nan,0,0};
    check(!soldier_arithmetic::clipFriction(demand,1),"0837AD74 unordered demand resticks");
    check(same(soldier_arithmetic::materialMean(16777216.0f,1.0f),8388608.0f),"0837B037 material mean");
    check(!rotation_arithmetic::unchanged(Vec3{0,nan,0},Vec3{0,0,0}),"081EADC3 unordered rotation changed");
    const Vec3 projection=soldier_arithmetic::impulseProjection(Vec3{1,2,3},Vec3{0,2,0});
    check(same(projection.x,-0.0f)&&same(projection.y,-2)&&same(projection.z,-0.0f),"0837B0D8 projection");
#else
    std::fprintf(stderr,"x87 instruction oracle requires an x86 host\n");
    return 77;
#endif
    extern int soldierTraversalArithmeticChecks();
    failures+=soldierTraversalArithmeticChecks();
    extern int objectMotionArithmeticChecks();
    failures+=objectMotionArithmeticChecks();
    extern int heightmapRayArithmeticChecks();
    failures+=heightmapRayArithmeticChecks();
    extern int vehicleConstraintArithmeticChecks();
    failures+=vehicleConstraintArithmeticChecks();
    std::printf("soldier arithmetic: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
#else
// The instruction oracle target is native UNIX only.
int main() { return 77; }
#endif
