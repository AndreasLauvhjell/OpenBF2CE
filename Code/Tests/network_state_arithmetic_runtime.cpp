// [TEMP] [CHOSEN, not recovered] Independent retail instruction oracles.
#include "../BF2/Physics/SoldierNetworkArithmetic.h"
#include "../BF2/Physics/ObjectNetworkArithmetic.h"
#include "../BF2/Physics/RotationNetworkArithmetic.h"
#include "../BF2/Physics/EngineNetworkArithmetic.h"
#include <cstdio>
#include <cstring>
#include <initializer_list>
using namespace dice::hfe;
namespace {
unsigned checks,failures,seed=0x8247da0;
bool same(float a,float b) { unsigned x,y; std::memcpy(&x,&a,4); std::memcpy(&y,&b,4); return x==y || (std::isnan(a)&&std::isnan(b)); }
void check(bool ok,const char* name) { ++checks; if (!ok) { if(failures<12) std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
#if defined(__i386__) || defined(__x86_64__)
// ELF 08247FC8..08248023; the original temporary control word truncates FISTP only.
unsigned pack(float v,float range,unsigned maximum,bool signedValue)
{
    long double value;
    if (signedValue) {
        const float half=.5f;
        __asm__ volatile("flds %1; fdivs %2; fld1; faddp; fmuls %3; fstpt %0"
            : "=m"(value) : "m"(v),"m"(range),"m"(half) : "st","st(1)");
    } else __asm__ volatile("flds %1; fstpt %0" : "=m"(value) : "m"(v) : "st");
    if (value<0) value=0; else if(value>1) value=1;
    const float scale=static_cast<float>(maximum);
    long long result; unsigned short old,truncate;
    __asm__ volatile("fnstcw %0" : "=m"(old)); truncate=old|0xc00;
    __asm__ volatile("fldt %1; fmuls %2; fldcw %3; fistpq %0; fldcw %4"
        : "=m"(result) : "m"(value),"m"(scale),"m"(truncate),"m"(old) : "st");
    return static_cast<unsigned>(result);
}
// ELF 0824B739..0824B7A1: the quotient and magnitude each have their own spill.
float unpack(unsigned q,unsigned maximum,float threshold,float range)
{
    const long long value=q,denominator=maximum;
    float quotient,magnitude,result; long double centre;
    __asm__ volatile("fildq %1; fildq %2; fdivrp; fstps %0"
        : "=m"(quotient) : "m"(value),"m"(denominator) : "st","st(1)");
    __asm__ volatile("flds %2; fadd %%st(0); fld1; fsubrp; fsts %0; fstpt %1"
        : "=m"(magnitude),"=m"(centre) : "m"(quotient) : "st","st(1)");
    if (std::fabs(magnitude)<=threshold) centre=0;
    __asm__ volatile("fldt %1; fmuls %2; fstps %0" : "=m"(result) : "m"(centre),"m"(range) : "st");
    return result;
}
// ELF 08247329..0824733A: subtract, multiply and add without a binary32 intermediate.
float interpolate(float first,float second,float fraction)
{
    float result;
    __asm__ volatile("flds %2; fsubs %1; fmuls %3; fadds %1; fstps %0"
        : "=m"(result) : "m"(first),"m"(second),"m"(fraction) : "st");
    return result;
}
// ELF 08234400 / 0823F61C: scale and normalization remain extended.
unsigned scaledPack(float v,long double range,unsigned maximum)
{
    const float half=.5f; long double value; long long result;
    __asm__ volatile("flds %1; fldt %2; fdivrp; fld1; faddp; fmuls %3; fstpt %0"
        : "=m"(value) : "m"(v),"m"(range),"m"(half) : "st","st(1)");
    if (value<0) value=0; else if(value>1) value=1;
    const long long scale=maximum; unsigned short old,truncate;
    __asm__ volatile("fnstcw %0" : "=m"(old)); truncate=old|0xc00;
    __asm__ volatile("fldt %1; fildq %2; fmulp; fldcw %3; fistpq %0; fldcw %4"
        : "=m"(result) : "m"(value),"m"(scale),"m"(truncate),"m"(old) : "st","st(1)");
    return static_cast<unsigned>(result);
}
// ELF 0823FC29..0823FC92 / 08235D69..08235D97: selectable live/stored
// magnitude, with a live threshold only in the dynamic-width decoder.
float decode(unsigned q,unsigned maximum,float range,bool stored,bool dynamic)
{
    const long long value=q,denominator=maximum; float quotient,spill,result;
    long double centre,threshold;
    __asm__ volatile("fildq %1; fildq %2; fdivrp; fstps %0"
        : "=m"(quotient) : "m"(value),"m"(denominator) : "st","st(1)");
    __asm__ volatile("flds %2; fadd %%st(0); fld1; fsubrp; fsts %0; fstpt %1"
        : "=m"(spill),"=m"(centre) : "m"(quotient) : "st","st(1)");
    const float two=2;
    if (dynamic) __asm__ volatile("flds %1; fildq %2; fdivrp; fstpt %0"
        : "=m"(threshold) : "m"(two),"m"(denominator) : "st","st(1)");
    else threshold=maximum==65535?3.0518044e-05f:.00048840052f;
    if (threshold>=std::fabs(stored?static_cast<long double>(spill):centre)) centre=0;
    __asm__ volatile("fldt %1; fmuls %2; fstps %0" : "=m"(result) : "m"(centre),"m"(range) : "st");
    return result;
}
// ELF 0823F263..0823F283 / 0823F4F0..0823F52A.
float fold(float value)
{
    const float range=180; float quotient,turns,result; int count;
    if (!(value>180||value<-180)) return value;
    const float positive=value>180?value:-value;
    __asm__ volatile("flds %1; fdivs %2; fstps %0" : "=m"(quotient) : "m"(positive),"m"(range) : "st");
    __asm__ volatile("cvttss2si %2,%0; cvtsi2ss %0,%%xmm0; movss %%xmm0,%1"
        : "=&r"(count),"=m"(turns) : "m"(quotient) : "xmm0");
    if (value>180) __asm__ volatile("flds %1; fmuls %2; fsubrs %3; fstps %0"
        : "=m"(result) : "m"(range),"m"(turns),"m"(value) : "st");
    else __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0"
        : "=m"(result) : "m"(range),"m"(turns),"m"(value) : "st");
    return result;
}
// ELF 08240BCF..08240D87: stored seam-test delta, original base.
float rotationLerp(float first,float second,long double fraction)
{
    float difference,low=first,high=second,result; const float full=360;
    __asm__ volatile("flds %1; fsubs %2; fstps %0" : "=m"(difference) : "m"(first),"m"(second) : "st");
    if (std::fabs(difference)>180) {
        if (low<0) __asm__ volatile("flds %0; fadds %1; fstps %0" : "+m"(low) : "m"(full) : "st");
        if (high<0) __asm__ volatile("flds %0; fadds %1; fstps %0" : "+m"(high) : "m"(full) : "st");
    }
    __asm__ volatile("flds %2; fsubs %1; fldt %3; fmulp; fadds %4; fstps %0"
        : "=m"(result) : "m"(low),"m"(high),"m"(fraction),"m"(first) : "st","st(1)");
    return result;
}
// ELF 08245371..08245403: reciprocal and vector delta do not spill.
float velocity(float current,float previous,long double span)
{
    if (!(span>0)) return 0;
    const float thousand=1000; float result;
    __asm__ volatile("fldt %3; fdivs %4; fld1; fdivp; flds %1; fsubs %2; fmulp; fstps %0"
        : "=m"(result) : "m"(current),"m"(previous),"m"(span),"m"(thousand) : "st","st(1)");
    return result;
}
// ELF 08236F93..0823703E: live span, seconds, factor and vector products.
float motion(float position,float speed,float time,float newest,long double span)
{
    const float thousand=1000; float result; long double seconds,factor;
    __asm__ volatile("fldt %1; fdivs %2; fstpt %0" : "=m"(seconds) : "m"(span),"m"(thousand) : "st");
    __asm__ volatile("flds %1; fsubs %2; fldt %3; fdivrp; fstpt %0"
        : "=m"(factor) : "m"(time),"m"(newest),"m"(span) : "st","st(1)");
    __asm__ volatile("flds %1; fldt %2; fmulp; fldt %3; fmulp; fadds %4; fstps %0"
        : "=m"(result) : "m"(speed),"m"(seconds),"m"(factor),"m"(position) : "st","st(1)");
    return result;
}
// ELF 0824181A..08241854: W/X/Y/Z association and live FSQRT result.
Quat normalize(Quat q)
{
    long double length; float epsilon=1.1920929e-7f;
    __asm__ volatile("flds %1; fmul %%st(0); flds %2; fmul %%st(0); faddp; flds %3; fmul %%st(0); faddp; flds %4; fmul %%st(0); faddp; fsqrt; fstpt %0"
        : "=m"(length) : "m"(q.w),"m"(q.x),"m"(q.y),"m"(q.z) : "st","st(1)");
    if (epsilon>length) return {0,0,0,1};
    float* values[4]={&q.w,&q.x,&q.y,&q.z};
    for (float* value:values) __asm__ volatile("flds %0; fldt %1; fdivrp; fstps %0" : "+m"(*value) : "m"(length) : "st","st(1)");
    return q;
}
// ELF 08246D16..08246D7C / 08241920..08241972: only X spills.
bool unchanged(const Vec3& first,const Vec3& second)
{
    float x; long double y,z;
    __asm__ volatile("flds %1; fsubs %2; fstps %0" : "=m"(x) : "m"(first.x),"m"(second.x) : "st");
    __asm__ volatile("flds %1; fsubs %2; fstpt %0" : "=m"(y) : "m"(first.y),"m"(second.y) : "st");
    __asm__ volatile("flds %1; fsubs %2; fstpt %0" : "=m"(z) : "m"(first.z),"m"(second.z) : "st");
    return std::fabs(x)<=1.1920929e-7f&&std::fabs(y)<=1.1920929e-7f&&std::fabs(z)<=1.1920929e-7f;
}
// ELF 0824785B..0824786D: the difference and seconds remain live.
float yaw(float first,float second,long double span)
{
    const float thousand=1000; float result;
    __asm__ volatile("flds %2; fsubs %1; fldt %3; fdivs %4; fdivrp; fstps %0"
        : "=m"(result) : "m"(first),"m"(second),"m"(span),"m"(thousand) : "st","st(1)");
    return result;
}
// ELF 08247955..082479F3: only the extrapolation fraction spills.
float soldierMotion(float position,float speed,long double elapsed,long double span)
{
    const float thousand=1000; float fraction,result; long double seconds;
    __asm__ volatile("fldt %1; fdivs %2; fstpt %0" : "=m"(seconds) : "m"(span),"m"(thousand) : "st");
    __asm__ volatile("fldt %1; fldt %2; fdivrp; fstps %0" : "=m"(fraction) : "m"(elapsed),"m"(span) : "st","st(1)");
    __asm__ volatile("flds %1; fldt %2; fmulp; fmuls %3; fadds %4; fstps %0"
        : "=m"(result) : "m"(speed),"m"(seconds),"m"(fraction),"m"(position) : "st","st(1)");
    return result;
}
// ELF 08235524..08235538 / 08235734..0823574A.
float rpm(unsigned q,float lower,float span,bool negative)
{
    const long long value=q,maximum=65535; float quotient,result;
    __asm__ volatile("fildq %1; fildq %2; fdivrp; fstps %0" : "=m"(quotient) : "m"(value),"m"(maximum) : "st","st(1)");
    if (negative) __asm__ volatile("flds %1; fmuls %2; fadds %3; fchs; fstps %0" : "=m"(result) : "m"(quotient),"m"(span),"m"(lower) : "st");
    else __asm__ volatile("flds %1; fmuls %2; fadds %3; fstps %0" : "=m"(result) : "m"(quotient),"m"(span),"m"(lower) : "st");
    return result;
}
// ELF 082414A4..082414BA: double ceil, float spill, CVTTSS2SI.
int health(float value)
{
    const double rounded=::ceil(static_cast<double>(value)); float spill; int result;
    __asm__ volatile("fldl %1; fstps %0" : "=m"(spill) : "m"(rounded) : "st");
    __asm__ volatile("cvttss2si %1,%0" : "=r"(result) : "m"(spill));
    return result;
}
// ELF 08234340..0823434A / 08238400..0823840A: unsigned bound and
// the hardware's modulo-32 shift count. Call only in the terminating domain.
unsigned rangeBits(unsigned span)
{
    const unsigned bound=span+1u;
    if (!bound) return 0;
    unsigned bits;
    __asm__ volatile("xorl %0,%0; 1: incl %0; movl $1,%%eax; shll %%cl,%%eax; decl %%eax; cmpl %%eax,%1; ja 1b"
        : "=&c"(bits) : "r"(bound) : "eax","cc");
    return bits;
}
float sample() { seed=seed*1664525u+1013904223u; return static_cast<float>(static_cast<int>(seed))/2147483648.f; }
#endif
}
int main()
{
#if (defined(__i386__) || defined(__x86_64__)) && DEDICATED && !defined(_MSC_VER)
    namespace a=soldier_network_arithmetic;
    namespace o=object_network_arithmetic;
    namespace r=rotation_network_arithmetic;
    namespace e=engine_network_arithmetic;
    const int old=std::fegetround();
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned maximum : {31u,127u,255u,1023u,4095u,65535u}) {
            for (int i=0;i<2000;++i) {
                const float v=sample()*800,range=(i%3==0?90.f:(i%3==1?360.f:50.f));
                check(a::packSigned(v,range,maximum)==pack(v,range,maximum,true),"0824801D live signed pack");
                const float unit=sample()*2;
                check(a::pack(bf2x87::wide(unit),maximum)==pack(unit,1,maximum,false),"08248577 unit pack");
                const float first=sample()*10000,second=sample()*10000,fraction=sample();
                check(same(a::interpolate(first,second,fraction),interpolate(first,second,fraction)),"0824733A interpolation");
            }
            const float threshold=maximum==65535?3.0518044e-05f:maximum==4095?.00048840052f:
                maximum==1023?.0019550342f:maximum==255?.0078431377f:.015748031f;
            for (unsigned q=0;q<=maximum;++q)
                check(same(a::unpackSigned(q,maximum,threshold,50),unpack(q,maximum,threshold,50)),"0824B7A1 decode all wire values");
        }
        for (unsigned width : {12u,16u}) {
            const unsigned maximum=(1u<<width)-1u;
            for (unsigned q=0;q<=maximum;++q) {
                check(same(r::unpack(q,width,180),decode(q,maximum,180,true,true)),"0823FC92 dynamic decode");
                check(same(e::unpack(q,maximum,1.25f,false),decode(q,maximum,1.25f,false,false)),"08235D97 live magnitude");
                check(same(e::unpack(q,maximum,1.25f,true),decode(q,maximum,1.25f,true,false)),"08235C15 stored magnitude");
            }
        }
        for (int i=0;i<4000;++i) {
            const float first=sample()*100000,second=sample()*10000;
            const long double fraction=static_cast<long double>(sample())/3;
            const long double scale=static_cast<long double>(second)*1.25L;
            check(e::pack(first,scale,65535)==scaledPack(first,scale,65535),"08234400 engine live scale");
            check(r::pack(first,scale,16)==scaledPack(first,scale,65535),"0823F61C rotation live scale");
            check(same(r::fold(first),fold(first)),"0823F283 quotient and integer rounding");
            check(same(r::interpolate(first,second,fraction),rotationLerp(first,second,fraction)),"08240D87 original seam base");
            const Vec3 v=o::velocity(Vec3{first,first,first},Vec3{second,second,second},fraction);
            check(same(v.x,velocity(first,second,fraction)),"08245403 live velocity");
            check(o::ceiledHealth(first)==health(first),"082414BA health ceil and truncation");
            const Vec3 predicted=o::extrapolateMotion(Vec3{first,first,first},Vec3{second,second,second},first,second,fraction);
            check(same(predicted.x,motion(first,second,first,second,fraction)),"0823703E motion extrapolation");
            Quat normalized={first,second,sample(),sample()};
            const Quat expected=normalize(normalized); o::normalize(normalized);
            check(same(normalized.w,expected.w)&&same(normalized.x,expected.x)&&same(normalized.y,expected.y)&&same(normalized.z,expected.z),"08241854 live quaternion normalization");
            const Vec3 oldPosition={first,second,first},newPosition={std::nextafter(first,second),second,first};
            check(o::unchanged(newPosition,oldPosition)==unchanged(newPosition,oldPosition),"08241972 object dirty comparison");
            check(a::unchanged(oldPosition,newPosition)==unchanged(oldPosition,newPosition),"08246D7C soldier dirty comparison");
            check(same(a::yawRate(first,second,fraction),yaw(first,second,fraction)),"0824786D live yaw rate");
            const Vec3 soldierPosition=a::extrapolate(Vec3{first,first,first},Vec3{second,second,second},scale,fraction);
            check(same(soldierPosition.x,soldierMotion(first,second,scale,fraction)),"082479F3 soldier extrapolation");
            const unsigned q=seed&65535;
            check(same(e::rpm(q,first,second,i&1),rpm(q,first,second,i&1)),"08235538 RPM decoder");
            const Vec3 simplePosition=o::extrapolate(Vec3{first,first,first},Vec3{second,second,second},fraction);
            check(same(simplePosition.x,soldierMotion(first,second,fraction,fraction)),"082454F4 simple extrapolation");
            const unsigned boundedSpan=seed&0x7ffffffeu;
            check(o::rangeBits(boundedSpan)==rangeBits(boundedSpan),"0823434A wrapped range width");
        }
        for (float value : {0.f,-0.f,180.f,-180.f,181.f,-181.f,2147483648.f,-2147483648.f,INFINITY,-INFINITY,NAN}) {
            check(same(r::fold(value),fold(value)),"0823F283 nonfinite and conversion boundary");
            check(o::ceiledHealth(value)==health(value),"082414BA integer indefinite");
        }
        for (unsigned span : {0u,1u,7u,8u,0x7ffffffeu,0xffffffffu})
            check(o::rangeBits(span)==rangeBits(span),"0823434A range endpoints");
    }
    std::fesetround(old);
    std::printf("network state arithmetic: %u checks, %u failures\n",checks,failures);
    return failures?1:0;
#else
    std::fprintf(stderr,"network state arithmetic requires native dedicated x87\n"); return 77;
#endif
}
