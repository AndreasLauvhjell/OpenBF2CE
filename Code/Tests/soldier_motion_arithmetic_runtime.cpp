// [TEMP] [CHOSEN, not recovered] Numeric instruction oracles without engine services.
#include "../BF2/Physics/SoldierPlayerInputArithmetic.h"
#include "../BF2/Physics/PlayerControlMotionArithmetic.h"
#include "../BF2/Physics/SoldierPoseArithmetic.h"
#include "../BF2/Physics/ZiplineMotionArithmetic.h"
#include "../BF2/Physics/SpringStateArithmetic.h"
#include "../BF2/Physics/ControlPointStateArithmetic.h"
#include <cstdio>
#include <cstring>
#include <cfenv>
#include <limits>
#include <initializer_list>
using namespace dice::hfe;
namespace {
int checks,failures;
bool same(float a,float b)
{ unsigned x,y; std::memcpy(&x,&a,4); std::memcpy(&y,&b,4); return x==y || (std::isnan(a)&&std::isnan(b)); }
void check(bool ok,const char* name)
{ ++checks; if (!ok) { if (failures<12) std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
#if (defined(__i386__) || defined(__x86_64__)) && DEDICATED && !defined(_MSC_VER)
// ELF 081A8A28..081A8A5C: JA starts the timer, JB retains its live positive remainder.
float decay(float value,float dt)
{
    if (!(value>0)) return value;
    float result; unsigned char positive;
    __asm__ volatile("flds %2; fsubs %3; fldz; fucomip %%st(1); fstps %0; setb %1"
        : "=m"(result),"=qm"(positive) : "m"(value),"m"(dt) : "st","cc","st(1)");
    return positive ? result : -1;
}
// ELF 081A8D45..081A8D8D: FSTS does not narrow the deadzone test.
float axis(float value)
{
    if (value < -1) value=-1; else if (value>1) value=1;
    const float sign=value>0 ? 1 : (value<0 ? -1 : 0),epsilon=.001f;
    float result; unsigned char zero;
    __asm__ volatile("flds %2; fmul %%st(0); fmuls %3; fsts %0; fabs; flds %4; "
        "fucomip %%st(1); fstp %%st(0); seta %1"
        : "=m"(result),"=qm"(zero) : "m"(value),"m"(sign),"m"(epsilon) : "st","cc","st(1)");
    return zero ? 0 : result;
}
// ELF 081A93B4..081A944A: Y/X/Z dot, factor, then direction products.
void projection(const Vec3& v,const Vec3& a,float factor,long double* out)
{
    __asm__ volatile("flds 4(%1); fmuls 4(%2); flds (%1); fmuls (%2); faddp; "
        "flds 8(%1); fmuls 8(%2); faddp; fmuls %3; fld %%st(0); fmuls (%2); fstpt (%0); "
        "fld %%st(0); fmuls 4(%2); fstpt 16(%0); fmuls 8(%2); fstpt 32(%0)"
        : : "r"(out),"r"(&v),"r"(&a),"m"(factor) : "st","memory","st(1)");
}
// ELF 081A93F8..081A94A0: first add zero, second add projection, Y/X/Z squares, FSQRT, FSTP.
void jump(const Vec3& v,const Vec3& f,const Vec3& s,float factor,Vec3& out,float& length)
{
    long double a[3],b[3]; projection(v,f,factor,a); projection(v,s,factor,b);
    __asm__ volatile("fldt (%2); fldz; faddp; fldt (%3); faddp; fsts (%1); fmul %%st(0); "
        "fldt 16(%2); fldz; faddp; fldt 16(%3); faddp; fsts 4(%1); fmul %%st(0); faddp; "
        "fldt 32(%2); fldz; faddp; fldt 32(%3); faddp; fsts 8(%1); fmul %%st(0); faddp; fsqrt; fstps %0"
        : "=m"(length) : "r"(&out),"r"(a),"r"(b) : "st","memory","st(1)","st(2)");
}
unsigned seed=0x81a8a00;
// ELF 0824C5B8..0824C616 / 0823152C..08231585, including the
// temporary truncating control word and signed 64-bit integer destination.
unsigned packed(float value,float range)
{
    const float half=.5f,scale=65535; long double t; long long q;
    __asm__ volatile("flds %1; fdivs %2; fld1; faddp; fmuls %3; fstpt %0"
        : "=m"(t) : "m"(value),"m"(range),"m"(half) : "st","st(1)");
    if (t<0) t=0; else if (t>1) t=1;
    unsigned short old,truncate;
    __asm__ volatile("fnstcw %0" : "=m"(old)); truncate=old|0xc00;
    __asm__ volatile("fldt %1; fmuls %2; fldcw %3; fistpq %0; fldcw %4"
        : "=m"(q) : "m"(t),"m"(scale),"m"(truncate),"m"(old) : "st");
    return static_cast<unsigned>(q);
}
// ELF 0819BC78..0819BCA4: gravity product, subtraction, scale, add, scale.
float regulated(float acceleration,float accelerationScale,float speed,float scale,float gravity,float modifier)
{
    long double value;
    __asm__ volatile("flds %5; fmuls %6; fsubrs %1; fmuls %2; fadds %3; fmuls %4; fstpt %0"
        : "=m"(value) : "m"(acceleration),"m"(accelerationScale),"m"(speed),"m"(scale),"m"(gravity),"m"(modifier) : "st");
    if (value < -1) value=-1; else if (value>1) value=1;
    float result;
    __asm__ volatile("fldt %1; fstps %0" : "=m"(result) : "m"(value) : "st");
    return result;
}
// ELF 0824CAB8..0824CB14 / 08231FC5..08231FFB / 0823204E..0823208E.
float unpacked(unsigned q,float range,bool storedMagnitude)
{
    const long long integer=q,denominator=65535; float t,copy,result;
    long double signedValue,magnitude; const float threshold=3.0518044e-05f;
    __asm__ volatile("fildq %1; fildq %2; fdivrp; fstps %0"
        : "=m"(t) : "m"(integer),"m"(denominator) : "st","st(1)");
    __asm__ volatile("flds %1; fadd %%st(0); fld1; fsubrp; fstpt %0"
        : "=m"(signedValue) : "m"(t) : "st","st(1)");
    if (storedMagnitude) {
        __asm__ volatile("fldt %1; fstps %0" : "=m"(copy) : "m"(signedValue) : "st");
        __asm__ volatile("flds %1; fabs; fstpt %0" : "=m"(magnitude) : "m"(copy) : "st");
    } else __asm__ volatile("fldt %1; fabs; fstpt %0" : "=m"(magnitude) : "m"(signedValue) : "st");
    if (magnitude<=threshold) signedValue=0;
    __asm__ volatile("fldt %1; fmuls %2; fstps %0" : "=m"(result) : "m"(signedValue),"m"(range) : "st");
    return result;
}
float sample()
{ seed=seed*1664525u+1013904223u; return static_cast<float>(static_cast<int>(seed))/2147483648.f; }
#endif
}
int main()
{
#if (defined(__i386__) || defined(__x86_64__)) && DEDICATED && !defined(_MSC_VER)
    namespace a=dice::hfe::world::soldier_player_input_arithmetic;
    const int old=std::fegetround();
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (int i=0;i<3000;++i) {
            const float value=sample(),dt=sample();
            float actual=value; a::decay(actual,dt);
            check(same(actual,decay(value,dt)),"081A8A3F timer live comparison");
            check(same(a::axis(value),axis(value)),"081A8D81 live axis deadzone");
            const Vec3 v{sample()*100,sample()*100,sample()*100},f{sample(),0,sample()},s{sample(),0,sample()};
            Vec3 expected; float length;
            jump(v,f,s,value,expected,length);
            const auto result=a::jump(v,f,s,value);
            check(same(result.velocity.x,expected.x)&&same(result.velocity.y,expected.y)&&same(result.velocity.z,expected.z)
                  && same(result.length,length),"081A9396 jump projections and length");
            check(dice::hfe::spring_state_arithmetic::pack(value*300)==packed(value*300,256),"0824C610 spring truncating pack");
            check(dice::hfe::control_point_state_arithmetic::pack(value*2)==packed(value*2,1.25f),"0823157C takeover truncating pack");
            check(same(dice::hfe::world::player_control_motion_arithmetic::regulate(value,dt,v.x,s.x,
                bf2x87::mul(bf2x87::wide(f.x),bf2x87::wide(s.z))),regulated(value,dt,v.x,s.x,f.x,s.z)),"0819BC78 live regulation products");
        }
        for (unsigned q=0;q<65536;++q) {
            check(same(dice::hfe::spring_state_arithmetic::unpack(q),unpacked(q,256,true)),"0824CB14 spring decode all wire values");
            for (bool stored : {false,true}) check(same(dice::hfe::control_point_state_arithmetic::unpack(q,stored),unpacked(q,1.25f,stored)),"08231FFB takeover decode all wire values");
        }
        check(same(a::facing(359,2,-9999,9999),1),"081A9110 positive wrapping");
        check(same(a::facing(-359,-2,-9999,9999),-1),"081A9154 negative wrapping");
        for (float value : {std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),
            -std::numeric_limits<float>::infinity(),-1.25f,1.25f,-.75f,-0.0f,0.0f,256.0f,-256.0f}) {
            check(dice::hfe::control_point_state_arithmetic::pack(value)==packed(value,1.25f),"0823157C invalid and clamp boundaries");
            check(dice::hfe::spring_state_arithmetic::pack(value)==packed(value,256),"0824C610 invalid and clamp boundaries");
        }
        if (mode==FE_TONEAREST)
            check(dice::hfe::control_point_state_arithmetic::pack(-.75f)==13106,
                "0823152C..0823157C takeover division stays extended before truncation");
        // ELF 0824C337 stores X, but 0824C35F compares Y before a float store.
        const float epsilon=std::ldexp(1.0f,-23),tiny=std::ldexp(1.0f,-48);
        check(dice::hfe::spring_state_arithmetic::unchanged({epsilon,0,0},{-tiny,0,0})==(mode!=FE_UPWARD),"0824C337 X difference spills");
        check(!dice::hfe::spring_state_arithmetic::unchanged({0,epsilon,0},{0,-tiny,0}),"0824C35F Y difference remains live");
        check(!dice::hfe::spring_state_arithmetic::unchanged({0,0,std::nanf("")},{0,0,0}),"0824C383 unordered position is dirty");
    }
    std::fesetround(old);
    namespace p=dice::hfe::world::soldier_pose_arithmetic;
    namespace z=dice::hfe::world::zipline_motion_arithmetic;
    namespace c=dice::hfe::world::player_control_motion_arithmetic;
    const Vec3 one{1,1,1},zero{0,0,0};
    const float right[3]={1,0,0},up[3]={0,1,0};
    check(same(p::lookAngle(right,up,false),-0.0f)&&same(p::lookAngle(right,up,true),0.0f),"081B2756 orthogonal look signed zeros");
    float settle=1;
    check(!p::settle(settle,.25f)&&same(settle,.75f),"081B287B head settle remainder");
    check(p::settle(settle,1)&&same(settle,0),"081B289E head settle zero gate");
    float head=5;
    check(same(p::head(head,0,.1f,2),4)&&same(head,4),"081B28E7 head rate and decreasing step");
    check(same(p::tangentAdjusted({.5f,0,0},{.1f,0,0}).x,0),"081B404B tangent speed cutoff");
    check(same(p::tangentAdjusted({.7f,1e-6f,0},{0,1e-6f,0}).x,.7f),"081B404B threshold is 3EFAE147 not rounded 0.49");
    check(same(p::tangentAdjusted({.1f,0,0},zero).x,.1f),"081B3F7D zero tangent bypasses cutoff");
    Mat4 identity{}; identity.m[0]=identity.m[5]=identity.m[10]=identity.m[15]=1;
    Vec3 displacement=zero;
    p::moveSpring(displacement,{1,2,3},identity.m,one,1);
    check(same(displacement.x,1)&&same(displacement.y,-1.3f)&&same(displacement.z,0),"081B4070 identity camera spring projections");
    const auto zoom=p::zoomAmplitude(one,{2,4,8},1,5,10,0);
    check(same(zoom.x,.75f)&&same(zoom.y,.625f)&&same(zoom.z,.5625f),"081B4493 zoom and reciprocal damping");
    Mat4 root=identity; root.m[12]=10;root.m[13]=20;root.m[14]=30;
    p::offsetSpring(root.m,identity.m,{2,4,8},{1,2,3});
    check(same(root.m[12],12)&&same(root.m[13],28)&&same(root.m[14],54),"081B43A1 camera spring affine offset");
    check(p::preferLocal({2,0,0},{1,0,0})&&!p::preferLocal({1.5f,0,0},{1,0,0}),"081B6742 local speed strict 1.5 gate");
    const auto hit=p::hitForce({0,0,2},3,7);
    check(same(hit.x,0)&&same(hit.y,0)&&same(hit.z,7),"081B70DD axial hit normalization");
    const auto ray=p::landingRay({0,0,0},2);
    check(same(ray.y,-2),"081B5234 short landing ray inserts downward component");
    const auto direction=z::searchDirection(one,2);
    check(same(direction.x,1.2f)&&same(direction.y,1.2f)&&same(direction.z,1.2f),"081CF289 basis first radius product");
    check(z::besideLadder(zero,zero,{.5f,100,.0f}),"081CF75B ladder ignores finite vertical separation");
    check(!z::besideLadder({0,std::numeric_limits<float>::infinity(),0},zero,zero),"081CF75B literal infinite Y-Y rejects ladder");
    Vec3 candidate;
    const auto exit=z::detached(candidate,{1,0,0},{-2,0,0},zero,10);
    check(same(candidate.x,-2)&&same(exit.y,-1.5f),"081D0891 projection has no lower clamp");
    const auto lifted=z::searchPosition({0,1,0},{0,2,0},true);
    check(same(lifted.y,3.9f),"081CF70C lift adds to live candidate sum");
    check(same(z::searchPosition({0,16777216,0},{0,.4f,0},true).y,16777218),"081CF70C candidate store does not round final Y sum");
    Vec3 start=zero;bf2x87::Real delta;
    const auto attached=z::attachment(start,bf2x87::wide(0),{0,10,0},{0,2,0},delta);
    check(same(attached.y,2)&&delta==bf2x87::wide(-8),"081D00C7 attachment signed endpoint difference");
    Vec3 line;
    check(same(z::lineLength(line,zero,{3,4,0}),5)&&same(line.x,3)&&same(line.y,4),"081D0778 line root and direction stores");
    check(z::reversed({0,0,10},zero,{0,0,1}),"081CFF2F direction selects nearer endpoint");
    const auto local=c::local(identity,{3,4,5},true);
    check(same(local.x,3)&&same(local.y,4)&&same(local.z,5),"0819B802 local acceleration projection");
    check(c::distanceSquared(zero,{3,4,12})==bf2x87::wide(169),"0819C79A live distance square");
    check(same(c::fade(.75f,.5f,1,1),.5f)&&same(c::angle(0),1),"0819BBDF angle and vertical fade");
    a::Jump clipped{{2,0,0},2}; a::clipJump(clipped,1,1);
    check(same(clipped.velocity.x,1),"081A94BD jump upper speed clip");
    check(same(a::flattened(1,0,false).x,1)&&same(a::flattened(0,0,true).x,0),"081A9211 flat direction unit and zero paths");
#else
    std::fprintf(stderr,"x87 instruction oracle requires native x86 dedicated build\n");
    return 77;
#endif
    std::printf("soldier motion arithmetic: %d checks, %d failures\n",checks,failures);
    return failures ? 1 : 0;
}
