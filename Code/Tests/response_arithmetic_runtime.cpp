// [TEMP] [CHOSEN, not recovered] Collision numeric subsets; no engine services.
#include "../BF2/Physics/ResponseArithmetic.h"
#include "../BF2/Physics/EngineArithmetic.h"
#include "../BF2/Physics/WingArithmetic.h"
#include "response_curve_oracle.h"
#include <cstdio>
#include <cstring>
#include <limits>
#include <initializer_list>
#include <cfenv>
#if DEDICATED && !defined(_MSC_VER)
using namespace dice::hfe;
using namespace dice::hfe::world::response_arithmetic;
namespace {
int failures;
unsigned bits(float f) { unsigned u; std::memcpy(&u,&f,4); return u; }
void check(bool ok,const char* name)
{ if (!ok) { if (failures<10) std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
bool same(long double a,Real b)
{ return (a==b && (a!=0 || std::signbit(a)==std::signbit(b))) || (std::isnan(a) && bf2x87::isNaN(b)); }
// [TEMP] A supplied zero answer isolates the caller arithmetic, not ASINF fidelity.
Real zeroAsin(float value) { check(value==0.5f,"ELF ASINF float argument"); return wide(0); }
}
int main()
{
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
    unsigned short old,extended;
    __asm__ volatile("fnstcw %0":"=m"(old)); extended=(old&~0x300u)|0x300u;
    __asm__ volatile("fldcw %0"::"m"(extended));
    unsigned state=0x836b090u;
    auto sample=[&]() { state=state*1664525u+1013904223u;
        const unsigned u=(state&0x807fffffu)|((119+(state>>24)%14)<<23);
        float f; std::memcpy(&f,&u,4); return f; };
    for (int i=0;i<100000;++i) {
        float a[7]={sample(),std::fabs(sample()),std::fabs(sample()),1,0,-1,-0.0f};
        check(same(frictionOracle(a),frictionCurveExtended(a[0],a[1],a[2])),"ELF complete friction curve");
        a[0]=sample();a[1]=sample();a[2]=std::fabs(sample());a[3]=std::fabs(sample());a[4]=std::fabs(sample());
        const long double expected=wheelOracle(a);
        const Real actual=wheelSpeedExtended(a[0],wide(a[1]),a[2],a[3],a[4]);
        if (!same(expected,actual) && failures<3)
            std::fprintf(stderr,"wheel (%a,%a,%a,%a,%a): ELF %La native %La\n",a[0],a[1],a[2],a[3],a[4],expected,static_cast<long double>(actual));
        check(same(expected,actual),"ELF complete wheel integration");
        // Verbatim x87 arithmetic from ELF 082A3041..082A3050, before clamp.
        const float previous=sample(),input=sample(),dt=sample(),scale=2.5f;
        long double accumulated;
        __asm__ volatile("flds %1; fmuls %2; fmuls %3; fadds %4; fstpt %0"
            : "=m"(accumulated) : "m"(input),"m"(scale),"m"(dt),"m"(previous) : "st");
        if (accumulated < -1) accumulated=-1;
        else if (accumulated > 1) accumulated=1;
        check(same(accumulated,world::engine_arithmetic::accumulatedInput(previous,input,dt)),"ELF live accumulated input");
        // ELF 082ACAD5..082ACAEA: FSTS timer does not pop before division by three.
        const float timer=sample(),coastSpeed=sample(),three=3;
        float savedTimer,coast;
        __asm__ volatile("flds %2; fsubs %3; fsts %0; fdivs %4; fmuls %5; fstps %1"
            : "=m"(savedTimer),"=m"(coast) : "m"(timer),"m"(dt),"m"(three),"m"(coastSpeed) : "st");
        float actualTimer=timer;
        check(bits(world::moment_arithmetic::rotorCoast(actualTimer,dt,coastSpeed))==bits(coast) &&
              bits(actualTimer)==bits(savedTimer),"ELF rotor timer store and live coast");
        // ELF 082ACB4D..082ACB58, in instruction order.
        const float modifier=sample(),rate=sample(),frame=sample();
        float angle;
        __asm__ volatile("flds %1; fmuls %2; fmuls %3; fadds %4; fstps %0"
            : "=m"(angle) : "m"(modifier),"m"(rate),"m"(frame),"m"(previous) : "st");
        check(bits(world::moment_arithmetic::rotorStep(previous,modifier,rate,frame))==bits(angle),"ELF rotor accumulated angle");
        // ELF 082AEF06..082AEF28, before its ordered +/-360 clamp and argument store.
        const float flap=std::fabs(sample()),wing=std::fabs(sample()),offset=sample();
        long double flapAngle;
        __asm__ volatile("flds %1; fmuls %2; flds %2; fadds %3; fdivrp; fsubs %4; fstpt %0"
            : "=m"(flapAngle) : "m"(previous),"m"(flap),"m"(wing),"m"(offset) : "st","st(1)");
        if (flapAngle < -360) flapAngle=-360;
        else if (flapAngle > 360) flapAngle=360;
        check(bits(world::wing_arithmetic::flapDeflection(previous,flap,wing,offset))==bits(static_cast<float>(flapAngle)),
              "ELF flap quotient and clamp");
        // ELF 082A8993..082A89A0 and 083717A2..083717BA: live norm before threshold/sweep consumers.
        const Vec3 velocity{sample(),sample(),sample()};
        long double norm;
        __asm__ volatile("flds %1; fmul %%st(0),%%st; flds %2; fmul %%st(0),%%st; faddp; flds %3; fmul %%st(0),%%st; faddp; fstpt %0"
            : "=m"(norm) : "m"(velocity.x),"m"(velocity.y),"m"(velocity.z) : "st","st(1)");
        check(same(norm,squaredXYZ(load(velocity))),"ELF live squared speed");
        // ELF 081A519B..081A51EA: subtract, multiply by one half, then add start.
        const float half=0.5f;
        float midpoint;
        __asm__ volatile("flds %1; fsubs %2; fmuls %3; fadds %2; fstps %0"
            : "=m"(midpoint) : "m"(input),"m"(previous),"m"(half) : "st");
        check(bits(world::moment_arithmetic::ropeMidpoint({previous,0,0},{input,0,0}).x)==bits(midpoint),
              "ELF rope midpoint instruction oracle");
        // ELF 0829FFA1..0829FFAF: doubled argument store followed by live quotient.
        const float duration=std::fabs(sample());
        float doubled;
        long double step;
        __asm__ volatile("flds %2; fadd %%st(0),%%st; fsts %0; fdivs %3; fstpt %1"
            : "=m"(doubled),"=m"(step) : "m"(dt),"m"(duration) : "st");
        float actualDt=dt;
        check(same(step,world::engine_arithmetic::clutchStep(actualDt,duration)) && bits(actualDt)==bits(doubled),
              "ELF clutch argument reuse and live quotient");
        // ELF 0836C9BA..0836C9D4: FSTS saves one ratio factor without popping.
        const float spin=std::fabs(sample())+1,slip=sample();
        float savedRatio,cubic;
        __asm__ volatile("flds %2; fdivs %3; fsts %0; fmul %%st(0),%%st; fmuls %0; fmuls %3; fstps %1"
            : "=m"(savedRatio),"=m"(cubic) : "m"(slip),"m"(spin) : "st");
        check(bits(contactDrive(wide(slip),spin,0,1))==bits(cubic),"ELF geared slip ratio store");
        // ELF 0836CCF3..0836CCFE: four repeated factors with no binary32 store.
        const float normal=std::fabs(sample());
        long double power;
        __asm__ volatile("flds %1; fmuls %1; fmuls %1; fmuls %1; fstpt %0"
            : "=m"(power) : "m"(normal) : "st");
        check(same(power,contactNormalPower(normal,3)),"ELF live friction normal power");
        // ELF 082A2480..082A24C3: relative input stays live through its square;
        // the signed quadratic narrows before addition of |input|*0.1f.
        const float density=sample(),projection=sample(),noEffect=std::fabs(sample()),tenth=0.1f;
        float quadratic;
        long double propeller;
        __asm__ volatile("flds %3; fmuls %4; fdivs %5; fsubrs %2; fld %%st(0); fabs; fmulp; fstps %0; flds %2; fabs; fmuls %6; fadds %0; fstpt %1"
            : "=m"(quadratic),"=m"(propeller) : "m"(input),"m"(density),"m"(projection),"m"(noEffect),"m"(tenth) : "st","st(1)");
        check(same(propeller,world::engine_arithmetic::propellerScalar(input,density,wide(projection),noEffect)),
              "ELF ordinary propeller quadratic spill");
    }
    for (float slip : {0.0f,-0.0f,1.0f,-1.0f,std::numeric_limits<float>::quiet_NaN()}) {
        float a[7]={slip,0.1f,0.7f,1,0,-1,-0.0f};
        check(same(frictionOracle(a),frictionCurveExtended(a[0],a[1],a[2])),"ELF friction selects");
        a[3]=0;a[4]=0;
        check(same(wheelOracle(a),wheelSpeedExtended(a[0],wide(a[1]),a[2],a[3],a[4])),"ELF wheel unordered selects");
    }
    __asm__ volatile("fldcw %0"::"m"(old));
#endif
    // ELF 08366B11..08366B9F: transformed offset remains live through subtraction.
    Mat4 m{};m.m[0]=0x1.000002p0f;m.m[4]=-1;m.m[5]=m.m[10]=m.m[15]=1;
    const Vec3 v{0x1.fffffep-1f,1,0};
    const Vector r=rotate(m,v);
    check(bits(store(r.x))==0x337ffffeu,"ELF live collision transform");
#if defined(__i386__) || defined(__x86_64__)
    // ELF 083AA09E..083AA0C4: spills at -A8/-AC/-A4 are Dy/Dz/Dx.
    // The pair Dy^2+Dx^2 is formed before the final addition of Dz^2.
    const float dx=0x1p-32f,dy=1,dz=0x1p-32f;
    long double edgeSquare;
    __asm__ volatile("flds %1; flds %2; fxch; fmul %%st(0); fxch; fmul %%st(0); fxch; "
        "flds %3; fmul %%st(0); faddp; faddp; fstpt %0"
        : "=m"(edgeSquare) : "m"(dy),"m"(dz),"m"(dx) : "st","st(1)","st(2)");
    check(edgeSquare==1 && add(add(mul(wide(dy),wide(dy)),mul(wide(dx),wide(dx))),
        mul(wide(dz),wide(dz)))==wide(edgeSquare),"ELF face-edge length association");
    check(add(mul(wide(dy),wide(dy)),add(mul(wide(dz),wide(dz)),mul(wide(dx),wide(dx))))>
        wide(edgeSquare),"face-edge reassociation distinguishes live sums");
#endif
    // ELF 08345FAD..08345FD4: Z+(Y+X), then a signed length-1 float store,
    // then ANDNPS clears its sign. Reversing the subtraction changes the decision.
    const int defaultFailures=failures;
    const int rounding=std::fegetround();
    std::fesetround(FE_UPWARD);
    const float a=0x1.ffffe2p-13f,b=0x1.00000ep-12f;
    const Real length=add(mul(wide(b),wide(b)),add(mul(wide(a),wide(a)),wide(1)));
    check(bits(std::fabs(store(sub(length,wide(1)))))==0x34000000u,
        "ELF ragdoll signed near-unit difference");
    check(bits(std::fabs(store(sub(wide(1),length))))==0x33ffffffu,
        "ragdoll reversed subtraction distinction");
#if defined(__i386__) || defined(__x86_64__)
    std::fesetround(FE_DOWNWARD);
    const Vec3 crossValue{-1,0x1.fffe02p-13f,0x1.0000fep-12f};
    Vec3 normalized;
    float difference;
    // ELF 08345F9B..08345FB5 and 08346000..08346028, after the cross stores.
    // No sqrtf fallback is reached for this positive finite squared length.
    __asm__ volatile(
        "flds (%2); fmul %%st(0); flds 4(%2); fmul %%st(0); faddp; "
        "flds 8(%2); fmul %%st(0); faddp; fld1; .byte 0xd8,0xe9; fstps %1; "
        "fsqrt; fld1; fdivp; flds (%2); fmul %%st(1); fstps (%3); "
        "flds 4(%2); fmul %%st(1); fstps 4(%3); fmuls 8(%2); fstps 8(%3)"
        : "=m"(normalized),"=m"(difference) : "r"(&crossValue),"r"(&normalized)
        : "memory","st","st(1)");
    const Real downLength=add(mul(wide(crossValue.z),wide(crossValue.z)),
        add(mul(wide(crossValue.y),wide(crossValue.y)),wide(1)));
    check(bits(std::fabs(difference))==0x33ffffffu &&
        bits(std::fabs(store(sub(downLength,wide(1)))))==0x33ffffffu &&
        bits(std::fabs(store(sub(wide(1),downLength))))==0x34000000u,
        "ELF ragdoll downward rounding retains the near-unit vector");
    check(normalized.x==-1 && normalized.y==0x1.fffep-13f && normalized.z==0x1.0000fcp-12f,
        "ELF ragdoll downward rounding changes returned components");
    const Vec3 nativeNormal=stored(times(load(crossValue),div(wide(1),root(downLength))));
    check(bits(nativeNormal.x)==bits(normalized.x) && bits(nativeNormal.y)==bits(normalized.y) &&
        bits(nativeNormal.z)==bits(normalized.z),"ELF ragdoll normalization native helpers");
#endif
    std::fesetround(rounding);
    std::printf("response directed-rounding diagnostics: %d failures\n",failures-defaultFailures);
    failures=defaultFailures;
    // ELF 08368FB5..08368FEC explicitly spills the same first tree vertex's X products.
    check(store(firstTreeVertex(m,v).x)==0,"ELF first tree vertex X spills");
    // ELF 0836B56E..0836B5A8: rounded epsilon test rejects a live denominator just above epsilon.
    const Vector axis{wide(0x1p-12f),wide(0x1p-12f),wide(0x1p-24f)};
    const Vector projected=projectOn(axis,axis);
    check(projected.x==wide(0) && projected.y==wide(0) && projected.z==wide(0),
        "ELF projection denominator test spills");
    check(projectOn(axis,axis,false).x==axis.x,"live projection denominator distinction");
    // ELF 08367E34..08367E61: the maximum share is the live 1-minimum, not its rounded copy.
    const Real high=sub(wide(1),wide(0.2f));
    check(clampedShare(0.95f,0.2f)==high && high!=wide(store(high)),"ELF live share clamp");
    // ELF 0836B440..0836B482: unit up removes all vertical gravity from the plane.
    check(store(slopeTorqueExtended({0,1,0},{1,0,0},2,3,wide(-9)))==0,"ELF slope on a level plane");
    check(store(slopeTorqueExtended({0,0,1},{0,1,0},2,3,wide(-9)))==-54,"ELF slope vertical component");
    float samples[102]={};samples[33]=1;samples[34]=2;
    // ELF 082A5EFD..082A5F47: live (1/3)*100 gives fraction 1/3, not the float coordinate's fraction.
    check(bits(store(world::engine_arithmetic::gearCurve(1,3,samples)))==0x3faaaaabu,"ELF live gear interpolation");
    // ELF 082A5F9A..082A5FD4: exact binary32 1/3 times 100, live fraction, torque one.
    check(bits(store(world::engine_arithmetic::torqueCurve(0x1.555556p-2f,samples,1)))==0x3faaaab3u,"ELF live torque interpolation");
    check(store(frictionCurveExtended(0.05f,0.1f,0.7f))==0.5f,"ELF rising friction");
    // ELF 082A0651..082A0659: neutral rejects positive throttle; forward retains it.
    check(world::engine_arithmetic::carTorqueFactor(0,0.5f,1,0.5f)==0 &&
        world::engine_arithmetic::carTorqueFactor(1,0.5f,1,0.5f)==0.25f,"ELF neutral and forward clutch selection");
    // ELF 082ABB8F..082ABBA8: Y/X cancellation precedes Z.
    check(world::wing_arithmetic::storedDirectionDot({1e20f,-1e20f,1},{1,1,1})==wide(1),"ELF lift Y/X/Z dot");
    // ELF 082ABB30..082ABB3D consumes the supplied ASINF answer live.
    check(world::wing_arithmetic::lift({1,0,0},{0.5f,0,0},1,zeroAsin)==mul(wide(0.125f),wide(0.0024999999f)),"ELF lift supplied ASINF answer");
    // ELF 082A1703..082A1723 returns 1-height/zeroAt without a float store.
    const Real density=world::engine_arithmetic::airDensity(1,wide(3));
    check(density==sub(wide(1),div(wide(1),wide(3))) && density!=wide(store(density)),"ELF live density return");
    // ELF 082A0CA6/082A0CBE: binary32 +/-0.1 lie outside binary64 +/-0.1.
    check(world::engine_arithmetic::braking(0.1f,-1) && world::engine_arithmetic::braking(-0.1f,1),
          "ELF binary64 brake boundaries");
    check(!world::engine_arithmetic::braking(std::nextafter(0.1f,0.0f),-1),"ELF brake interior");
    // ELF 0836D0D4..0836D176: reclip tests the original norm and scales the first output.
    const Vec3 originalForce{10,0,0};
    Vec3 clipped=originalForce;
    check(clipContactFriction(clipped,load(originalForce),wide(4)) && clipped.x==4,
          "ELF gripping clamp");
    check(clipContactFriction(clipped,load(originalForce),wide(2)) && bits(clipped.x)==bits(0.8f),
          "ELF sliding reclip retains original norm");
    // ELF 081A51A9/081A51B0 spill differences even when the midpoint is finite.
    const float maximum=std::numeric_limits<float>::max();
    std::feclearexcept(FE_ALL_EXCEPT);
    const Vec3 cancelling=world::moment_arithmetic::ropeMidpoint({maximum,0,0},{-maximum,0,0});
    check(cancelling.x==0 && (std::fetestexcept(FE_OVERFLOW)&FE_OVERFLOW)!=0,
          "ELF rope difference scratch-store overflow");
    std::printf("collision numeric checks: %d failures\n",failures);
    return failures!=0;
}
#else
int main() { std::fputs("collision instruction checks require the native dedicated image\n",stderr); return 77; }
#endif
