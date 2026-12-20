// [TEMP] [CHOSEN, not recovered] Independent ia-32 instruction transcriptions.
#include "../BF2/Game/Objects/ActiveObjectArithmetic.h"
#include "../BF2/Animation/BoneAnimation/BoneTickArithmetic.h"
#include "../BF2/Sound/SoundTickArithmetic.h"
#include "../BF2/Sound/EngineSound.h"
#include <cfenv>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <type_traits>
#include <sys/wait.h>
#include <unistd.h>
#if defined(__i386__) || defined(__x86_64__)
#include <xmmintrin.h>
#endif
using dice::hfe::Vec3;
namespace actual=dice::hfe::active_object_arithmetic;
static_assert(std::is_same<decltype(std::declval<dice::hfe::EngineSound&>().update(false,0,0)),void>::value,
    "ELF 083F1C3D leaves no floating result");
namespace {
unsigned seed=0x19770313;
float sample() {
    seed=seed*1664525u+1013904223u;
    const std::uint32_t bits=(seed&0x807fffffu)|(((seed>>24)%70+90)<<23);
    float value; std::memcpy(&value,&bits,4); return value;
}
bool same(float a,float b) { return (std::isnan(a)&&std::isnan(b)) || std::memcmp(&a,&b,4)==0; }
bool same(long double a,long double b) { return (std::isnan(a)&&std::isnan(b)) || (a==b && (a!=0 || std::signbit(a)==std::signbit(b))); }
unsigned failures;
void require(bool ok,const char* name) { if (!ok) { if(failures<12)std::fprintf(stderr,"%s failed seed=%08x\n",name,seed); ++failures; } }
#if defined(__i386__) || defined(__x86_64__)
long double sum(float x,float y,float z) {
    long double r;
    // 080F6F1D..080F6F3C; no FSTPS of the squares or sum.
    asm volatile("flds %1; fmul %%st(0),%%st; flds %2; fmul %%st(0),%%st; faddp;"
                 "flds %3; fmul %%st(0),%%st; faddp; fstpt %0"
        : "=m"(r) : "m"(x),"m"(y),"m"(z) : "st","st(1)");
    return r;
}
float vertex(float x,float y,float z,const Vec3& v) {
    float r;
    asm volatile("flds %1; fmuls %4; flds %2; fmuls %5; faddp; flds %3; fmuls %6; faddp; fstps %0"
        : "=m"(r) : "m"(x),"m"(y),"m"(z),"m"(v.x),"m"(v.y),"m"(v.z) : "st","st(1)");return r;
}
void sweep(float objectY,const Vec3& p,bool extend,Vec3& center,Vec3& delta) {
    long double bottom=1,top=-1;
    if(extend) {
        asm volatile("flds %2; fsubrs %1; fld1; fchs; fucomi %%st(1),%%st; fcmovnbe %%st(1),%%st; fstpt %0; fstp %%st(0)"
            : "=m"(bottom) : "m"(objectY),"m"(p.y) : "st","st(1)","cc");
        asm volatile("flds %2; fsubrs %1; fld1; fucomip %%st(1),%%st; fld1; fcmovbe %%st(1),%%st; fstpt %0; fstp %%st(0)"
            : "=m"(top) : "m"(objectY),"m"(p.y) : "st","st(1)","cc");
    }
    delta={0,0,0};const float zero=0;
    asm volatile("fldt %1; fldt %2; fsubrp; fstps %0" : "=m"(delta.y) : "m"(top),"m"(bottom) : "st","st(1)");
    asm volatile("flds %3; fadds %6; fstps %0; fldt %7; fadds %4; fstps %1; flds %5; fadds %6; fstps %2"
        : "=m"(center.x),"=m"(center.y),"=m"(center.z) : "m"(p.x),"m"(p.y),"m"(p.z),"m"(zero),"m"(bottom) : "st");
}
long double distance(const Vec3& a,const Vec3& b,Vec3* delta=nullptr) {
    long double squared,root;
    Vec3 scratch;
    // 081BA354..081BA3A9 and 081907C4..08190813: FSTS, then live FMUL.
    asm volatile("flds %[bx]; fsubs %[ax]; fsts %[dx]; fmul %%st(0),%%st;"
        "flds %[by]; fsubs %[ay]; fsts %[dy]; fmul %%st(0),%%st; faddp;"
        "flds %[bz]; fsubs %[az]; fsts %[dz]; fmul %%st(0),%%st; faddp;"
        "fstpt %[s]"
        : [s] "=m"(squared),[dx] "=m"(scratch.x),[dy] "=m"(scratch.y),[dz] "=m"(scratch.z)
        : [ax] "m"(a.x),[ay] "m"(a.y),[az] "m"(a.z),[bx] "m"(b.x),[by] "m"(b.y),[bz] "m"(b.z)
        : "st","st(1)");
    asm volatile("fldt %1; fsqrt; fstpt %0" : "=m"(root) : "m"(squared) : "st");
    if (std::isnan(root)) {
        float arg;
        asm volatile("fldt %1; fstps %0" : "=m"(arg) : "m"(squared) : "st");
        root=::sqrtf(arg);
    }
    if(delta) *delta=scratch;
    return root;
}
long double decay(float& timer,float dt) {
    long double r;
    asm volatile("flds %0; fsubs %2; fsts %0; fstpt %1" : "+m"(timer),"=m"(r) : "m"(dt) : "st");
    return r;
}
float quotient(long double a,float b) {
    float r; asm volatile("fldt %1; fdivs %2; fstps %0" : "=m"(r) : "m"(a),"m"(b) : "st"); return r;
}
bool refresh(double time,float stamp) {
    unsigned char r;
    asm volatile("fld1; fldl %1; fsubs %2; fucomip %%st(1),%%st; fstp %%st(0); setae %0"
        : "=qm"(r) : "m"(time),"m"(stamp) : "st","st(1)","cc"); return r;
}
bool terrainSnap(float bottom,float y,long double height) {
    unsigned char r;
    asm volatile("fldt %3; fsubrs %2; flds %1; fchs; fucomip %%st(1),%%st; fstp %%st(0); seta %0"
        : "=qm"(r) : "m"(bottom),"m"(y),"m"(height) : "st","st(1)","cc");return r;
}
bool upsideDown(const Vec3& a,const Vec3& b) {
    unsigned char r;const float bound=.30000001f;
    asm volatile("flds %2; fmuls %5; flds %1; fmuls %4; faddp; flds %3; fmuls %6; faddp; flds %7; fucomip %%st(1),%%st; fstp %%st(0); seta %0"
        : "=qm"(r) : "m"(a.x),"m"(a.y),"m"(a.z),"m"(b.x),"m"(b.y),"m"(b.z),"m"(bound) : "st","st(1)","cc");return r;
}
float regenerate(float stock,float dt,float rate,float bound,bool liveCompare) {
    float r; long double live;
    // 081BA789..081BA7C5 / 081BA997..081BA9B4.
    asm volatile("flds %2; fmuls %3; fadds %4; fsts %0; fstpt %1"
        : "=m"(r),"=m"(live) : "m"(dt),"m"(rate),"m"(stock) : "st");
    if(!liveCompare) asm volatile("flds %1; fstpt %0" : "=m"(live) : "m"(r) : "st");
    asm volatile("flds %1; fldt %2; fucomip %%st(1),%%st; jbe 1f; fstps %0; jmp 2f;"
        "1: fstp %%st(0); 2:"
        : "+m"(r) : "m"(bound),"m"(live) : "st","st(1)","cc");return r;
}
int amount(float time,float rate) {
    int r; float scratch;
    asm volatile("flds %2; fchs; fmuls %3; fstps %1; cvttss2si %1,%0"
        : "=r"(r),"=m"(scratch) : "m"(time),"m"(rate) : "st"); return r;
}
float depotTime(float time,int count,float inverse) {
    float r,scratch;
    asm volatile("cvtsi2ss %2,%%xmm0; movss %%xmm0,%1; flds %1; fmuls %3; fadds %4; fstps %0"
        : "=m"(r),"=m"(scratch) : "r"(count),"m"(inverse),"m"(time) : "st","xmm0"); return r;
}
float ammoLeft(float stock,int requested,unsigned unused,bool limited) {
    float r,scratch; const std::int64_t u=unused;
    if(limited) {
        asm volatile("fildll %2; fsubrs %1; fsubrs %1; fstps %0"
            : "=m"(r) : "m"(stock),"m"(u) : "st");
    } else {
        asm volatile("fildll %2; cvtsi2ss %3,%%xmm0; movss %%xmm0,%1; flds %1;"
            "fsubp; fsubrs %4; fstps %0"
            : "=m"(r),"=m"(scratch) : "m"(u),"r"(requested),"m"(stock) : "st","st(1)","xmm0");
    }
    return r;
}
int leftover(float a,float maximum,float current) {
    int r; float scratch;
    asm volatile("flds %2; fsubs %3; fsubrs %4; fstps %1; cvttss2si %1,%0"
        : "=r"(r),"=m"(scratch) : "m"(maximum),"m"(current),"m"(a) : "st"); return r;
}
int used(float a,int left) {
    int r;float scratch;
    if(left<0) { asm volatile("cvttss2si %1,%0" : "=r"(r) : "m"(a)); return r; }
    asm volatile("cvtsi2ss %2,%%xmm0; movss %%xmm0,%1; flds %1; fsubrs %3; fstps %1; cvttss2si %1,%0"
        : "=r"(r),"=m"(scratch) : "r"(left),"m"(a) : "st","xmm0");return r;
}
Vec3 advance(const Vec3& base,const Vec3& dir,long double step) {
    Vec3 r;
    asm volatile("fldt %[s]; flds %[x]; fmul %%st(1),%%st; fadds %[bx]; fstps %[rx];"
        "flds %[y]; fmul %%st(1),%%st; fadds %[by]; fstps %[ry];"
        "fmuls %[z]; fadds %[bz]; fstps %[rz]"
        : [rx] "=m"(r.x),[ry] "=m"(r.y),[rz] "=m"(r.z)
        : [s] "m"(step),[x] "m"(dir.x),[y] "m"(dir.y),[z] "m"(dir.z),[bx] "m"(base.x),[by] "m"(base.y),[bz] "m"(base.z)
        : "st","st(1)"); return r;
}
long double step(float remaining,int tries,int attempt) {
    long double r;float a,b;
    asm volatile("cvtsi2ss %3,%%xmm0; movss %%xmm0,%1; cvtsi2ss %4,%%xmm0; movss %%xmm0,%2;"
        "flds %1; fdivrs %5; fmuls %2; fstpt %0"
        : "=m"(r),"=m"(a),"=m"(b) : "r"(tries),"r"(attempt),"m"(remaining) : "st","xmm0");return r;
}
long double wideDifference(float a,float b) {
    long double r;asm volatile("flds %1; fsubs %2; fstpt %0" : "=m"(r) : "m"(a),"m"(b) : "st");return r;
}
float narrow(long double value) {
    float r;asm volatile("fldt %1; fstps %0" : "=m"(r) : "m"(value) : "st");return r;
}
long double root(long double v,bool doubleArgument=false) {
    long double r;asm volatile("fldt %1; fsqrt; fstpt %0" : "=m"(r) : "m"(v) : "st");
    if(std::isnan(r)) {
        if(doubleArgument) { double d;asm volatile("fldt %1; fstpl %0" : "=m"(d) : "m"(v) : "st");r=::sqrt(d); }
        else r=::sqrtf(narrow(v));
    }return r;
}
Vec3 scale(const Vec3& v,long double amount) {
    Vec3 r;
    asm volatile("fldt %[s]; flds %[x]; fmul %%st(1),%%st; fstps %[rx];"
        "flds %[y]; fmul %%st(1),%%st; fstps %[ry]; fmuls %[z]; fstps %[rz]"
        : [rx] "=m"(r.x),[ry] "=m"(r.y),[rz] "=m"(r.z)
        : [s] "m"(amount),[x] "m"(v.x),[y] "m"(v.y),[z] "m"(v.z) : "st","st(1)");return r;
}
Vec3 normalize(Vec3 stored,long double x,long double y,long double z,bool storedUnitDelta=true,long double* segment=nullptr) {
    long double squared,inverse,liveDifference;float difference;const float one=1,epsilon=FLT_EPSILON;
    // 081C79CF..081C7AB8: sum of live differences, float unit-delta scratch, live root/reciprocal.
    asm volatile("fldt %3; fmul %%st(0),%%st; fldt %4; fmul %%st(0),%%st; faddp;"
        "fldt %5; fmul %%st(0),%%st; faddp; fstpt %0; fldt %0; fsubs %6; fsts %1; fstpt %2"
        : "=m"(squared),"=m"(difference),"=m"(liveDifference) : "m"(x),"m"(y),"m"(z),"m"(one) : "st","st(1)");
    if(epsilon>std::fabs(storedUnitDelta?static_cast<long double>(difference):liveDifference))return stored;
    if(epsilon>std::fabs(squared))return {0,0,0};
    const long double length=root(squared);
    if(segment&&std::isnan(length))*segment=narrow(*segment);
    asm volatile("fldt %1; fld1; fdivp; fstpt %0" : "=m"(inverse) : "m"(length) : "st","st(1)");
    return scale(stored,inverse);
}
float boneBlend(float a,float b,float weight) {
    float r;asm volatile("flds %2; fsubs %1; fmuls %3; fadds %1; fstps %0"
        : "=m"(r) : "m"(a),"m"(b),"m"(weight) : "st");return r;
}
float boneTranslation(const Vec3& v,const Vec3& p,float base) {
    float r;asm volatile("flds %1; fmuls %4; flds %2; fmuls %5; faddp; flds %3; fmuls %6; faddp; fadds %7; fstps %0"
        : "=m"(r) : "m"(v.x),"m"(v.y),"m"(v.z),"m"(p.x),"m"(p.y),"m"(p.z),"m"(base) : "st","st(1)");return r;
}
float intensity(long double value);
void soundLoad(float& value,float& first,float& second,bool on,float input) {
    // 083F1B5A..083F1BDD, including 083F1C60/67/70/77 branch targets.
    const float low=-.2f,high=.2f;const int enabled=on;
    asm volatile(
        "flds %[input]; test %[on],%[on]; jz 1f; fld1; fld %%st(0); fldz; jmp 2f;"
        "1: fldz; fld %%st(0); fld1; fxch %%st(2);"
        "2: flds %[value]; fxch %%st(2); fmul %%st(4),%%st; flds %[low]; flds %[high];"
        "fxch %%st(2); fsub %%st(4),%%st; fxch %%st(1); fucomi %%st(1),%%st; ja 3f;"
        "fstp %%st(0); fucomi %%st(1),%%st; fcmovnbe %%st(1),%%st; jmp 4f;"
        "3: fstp %%st(1);"
        "4: fstp %%st(1); faddp %%st,%%st(2); fld %%st(0); fxch %%st(2); fsts %[value];"
        "fsubr %%st(3),%%st; fxch %%st(1); fucomi %%st(1),%%st; ja 5f;"
        "fstp %%st(2); fucomi %%st(2),%%st; fld %%st(2); fcmovbe %%st(1),%%st;"
        "fstp %%st(1); fxch %%st(1); jmp 6f;"
        "5: fstp %%st(1);"
        "6: flds %[value]; fxch %%st(2); fstps %[first]; fld %%st(0); fucomip %%st(2),%%st; ja 7f;"
        "fstp %%st(0); fucomi %%st(1),%%st; fcmovnbe %%st(1),%%st; jmp 8f;"
        "7: fstp %%st(1);"
        "8: fstp %%st(1); fstps %[second]; fstp %%st(0)"
        : [value] "+m"(value),[first] "=m"(first),[second] "=m"(second)
        : [input] "m"(input),[on] "r"(enabled),[low] "m"(low),[high] "m"(high)
        : "st","st(1)","st(2)","st(3)","st(4)","st(5)","st(6)","cc");
}
struct SoundNoise {long double lower,span,upper;};
SoundNoise soundNoise(float rpm,float wheel,float material,const Vec3& speed) {
    long double amount,squared,lower,span,upper;
    const float five=5,one=1,six=6.5f,tenth=.1f,low=-.30000001f,thirty=30,twentyThree=23,two=2,zero=0;
    asm volatile("flds %1; fmuls %4; fadds %5; fdivrs %6; flds %7; fmuls %3; fmuls %2; fmulp; fstpt %0"
        : "=m"(amount) : "m"(rpm),"m"(wheel),"m"(material),"m"(five),"m"(one),"m"(six),"m"(tenth) : "st","st(1)");
    squared=sum(speed.x,speed.y,speed.z);long double length;unsigned char fallback;
    // 083F216C..083F217E / 083F232D..083F233E: test FSQRT before the library call.
    asm volatile("fldt %2; fsqrt; fucomi %%st(0),%%st; setp %1; fstpt %0"
        : "=m"(length),"=qm"(fallback) : "m"(squared) : "st","cc");
    if(fallback) {
        float storedAmount,argument;
        asm volatile("fldt %2; fstps %0; fldt %3; fstps %1"
            : "=m"(storedAmount),"=m"(argument) : "m"(amount),"m"(squared) : "st");
        length=::sqrtf(argument);amount=storedAmount;
    }
    asm volatile("fldt %1; fmuls %2; fstpt %0" : "=m"(lower) : "m"(amount),"m"(low) : "st");
    asm volatile("fldt %1; fldt %2; fsubrp; fstpt %0" : "=m"(span) : "m"(amount),"m"(lower) : "st","st(1)");
    asm volatile("fldt %1; fdivs %2; fmuls %3; fadds %4; fsubs %5; fstpt %0"
        : "=m"(upper) : "m"(length),"m"(thirty),"m"(twentyThree),"m"(two),"m"(zero) : "st");return {lower,span,upper};
}
float soundDraw(float draw,long double span,long double base) {
    float r;const float unit=5.9604645e-08f;
    asm volatile("flds %1; fmuls %4; fldt %2; fmulp; fldt %3; faddp; fstps %0"
        : "=m"(r) : "m"(draw),"m"(span),"m"(base),"m"(unit) : "st","st(1)");return r;
}
int cvtt(float value) {int r;asm volatile("cvttss2si %1,%0" : "=r"(r) : "m"(value));return r;}
float swayTime(int gear,float first,float last) {
    float r,scratch;const int n=gear-1;const float five=5;
    asm volatile("cvtsi2ss %2,%%xmm0; movss %%xmm0,%1; flds %4; fsubs %3; flds %1; fdivs %5; fmulp; fadds %3; fstps %0"
        : "=m"(r),"=m"(scratch) : "r"(n),"m"(first),"m"(last),"m"(five) : "st","st(1)","xmm0");return r;
}
float swayAmplitude(int gear,int old,bool on,float time,float first,float last) {
    float r,scratch;long double live;
    asm volatile("cvtsi2ss %3,%%xmm0; movss %%xmm0,%2; flds %6; fsubs %5; fmuls %2; fadds %5; fmuls %4; fsts %0; fstpt %1"
        : "=m"(r),"=m"(live),"=m"(scratch) : "r"(gear),"m"(time),"m"(first),"m"(last) : "st","xmm0");
    if(old>gear) {const float half=.5f;asm volatile("fldt %1; fmuls %2; fstps %0" : "=m"(r) : "m"(live),"m"(half) : "st");}
    else if(!on) {const float zero=0;asm volatile("flds %1; fmuls %0; fstps %0" : "+m"(r) : "m"(zero) : "st");}return r;
}
float swayPhase(float remainder,int gear,float first,float last) {
    float r,scratch;const float bias=.85000002f;
    asm volatile("cvtsi2ss %3,%%xmm0; movss %%xmm0,%1; flds %5; fsubs %4; fmuls %1; fadds %4; flds %2; fmuls %6; fmulp; fstps %0"
        : "=m"(r),"=m"(scratch) : "m"(remainder),"r"(gear),"m"(first),"m"(last),"m"(bias) : "st","st(1)","xmm0");return r;
}
bool soundPhase(float length,float time) {
    unsigned char r;const float half=.5f;
    asm volatile("flds %2; flds %1; fmuls %3; fucomip %%st(1),%%st; fstp %%st(0); seta %0"
        : "=qm"(r) : "m"(length),"m"(time),"m"(half) : "st","st(1)","cc");return r;
}
float rotation(float value,float direction,float speed,float dt) {
    float r;long double live;const float full=360;
    asm volatile("flds %2; fmuls %3; fmuls %4; fadds %5; fsts %0; fstpt %1"
        : "=m"(r),"=m"(live) : "m"(direction),"m"(speed),"m"(dt),"m"(value) : "st");
    if(live>360) asm volatile("fldt %1; fsubs %2; fstps %0" : "=m"(r) : "m"(live),"m"(full) : "st");
    if(-360>r) asm volatile("flds %0; fadds %1; fstps %0" : "+m"(r) : "m"(full) : "st");
    return r;
}
bool translation(Vec3& current,const Vec3& finish,const Vec3& direction,float dt,float speed) {
    long double amount;asm volatile("flds %1; fmuls %2; fstpt %0" : "=m"(amount) : "m"(dt),"m"(speed) : "st");
    long double remaining=distance(current,finish);
    const Vec3 s=scale(direction,amount);
    const long double squared=sum(s.x,s.y,s.z);
    long double length=root(squared);
    if(std::isnan(length)) {
        remaining=narrow(remaining); // ELF 081C75F0 before SQRTF
        volatile float argument=narrow(squared);
        length=::sqrtf(argument);
    }
    unsigned char moving;
    // ELF 081C7533..081C7537: JB tests CF, including unordered.
    asm volatile("fldt %2; fldt %1; fucomip %%st(1),%%st; fstp %%st(0); setb %0"
        : "=qm"(moving) : "m"(length),"m"(remaining) : "st","st(1)","cc");
    if(moving) {
        current=advance(current,s,1);return false;
    }current=finish;return true;
}
float intensity(long double value) {
    float r;
    // 083F1C00..083F1C12 / 083F1C55: JA and FCMOVNBE leave unordered live.
    asm volatile("fldt %1; fldz; fucomi %%st(1),%%st; fld1; ja 1f;"
        "fstp %%st(1); fxch %%st(1); fucomi %%st(1),%%st; fcmovnbe %%st(1),%%st; jmp 2f;"
        "1: fstp %%st(0); 2: fstp %%st(1); fstps %0"
        : "=m"(r) : "m"(value) : "st","st(1)","st(2)","cc");return r;
}
void shake(float& value,const Vec3& own,const Vec3& other,float range) {
    const long double d=distance(own,other);long double strength;
    asm volatile("fldt %1; fsubrs %2; fdivs %2; fstpt %0" : "=m"(strength) : "m"(d),"m"(range) : "st");
    // 081DC6A0..081DC6B3: the live strength is compared before FSTPS.
    asm volatile("flds %0; fldt %1; fucomip %%st(1),%%st; fstp %%st(0); jbe 1f;"
        "fldt %1; fstps %0; 1:"
        : "+m"(value) : "m"(strength) : "st","st(1)","cc");
}
float forward(const Vec3& v,const Vec3& f) {
    float r;
    asm volatile("flds %[x]; fmuls %[fx]; fstps %[r]; flds %[y]; fmuls %[fy]; fadds %[r]; fstps %[r];"
        "flds %[z]; fmuls %[fz]; fadds %[r]; fstps %[r]"
        : [r] "=m"(r) : [x] "m"(v.x),[y] "m"(v.y),[z] "m"(v.z),[fx] "m"(f.x),[fy] "m"(f.y),[fz] "m"(f.z) : "st");return r;
}
long double effectScale(float low,float high,const float (&f)[6]) {
    long double r;
    asm volatile("flds %1; fsubs %2; fmuls %3; fmuls %4; fmuls %5; fmuls %6; fmuls %7; fmuls %8; fadds %2; fstpt %0"
        : "=m"(r) : "m"(high),"m"(low),"m"(f[0]),"m"(f[3]),"m"(f[4]),"m"(f[2]),"m"(f[1]),"m"(f[5]) : "st");return r;
}
int percent(float hp,float maximum) {
    const float hundred=100;double argument;
    asm volatile("flds %1; fdivs %2; fmuls %3; fstpl %0" : "=m"(argument) : "m"(hp),"m"(maximum),"m"(hundred) : "st");
    const double ceiling=std::ceil(argument);float stored;int r;
    asm volatile("fldl %2; fstps %1; cvttss2si %1,%0" : "=r"(r),"=m"(stored) : "m"(ceiling) : "st");return r;
}
bool after(float time,float delay,float stamp) {
    unsigned char r;
    asm volatile("flds %1; fadds %2; flds %3; fucomip %%st(1),%%st; fstp %%st(0); seta %0"
        : "=qm"(r) : "m"(delay),"m"(stamp),"m"(time) : "st","st(1)","cc");return r;
}
float jitter(float time,int draw) {
    float r,scratch;const float unit=5.9604645e-08f,spread=.30000001f,zero=0;
    asm volatile("cvtsi2ss %2,%%xmm0; movss %%xmm0,%1; flds %1; fmuls %3; fmuls %4; fadds %5; fsubrs %6; fstps %0"
        : "=m"(r),"=m"(scratch) : "r"(draw),"m"(unit),"m"(spread),"m"(zero),"m"(time) : "st","xmm0");return r;
}
float wreckRemaining(float duration,float stamp,float time,bool& expired) {
    float r;unsigned char e;
    // 0821C5AB..0821C5C9: FCMOVBE also selects zero on unordered.
    asm volatile("fldz; flds %2; fadds %3; fsubs %4; fucomi %%st(1),%%st; fcmovbe %%st(1),%%st;"
        "fxch %%st(1); fucomi %%st(1),%%st; fxch %%st(1); fstps %0; setae %1; fstp %%st(0)"
        : "=m"(r),"=qm"(e) : "m"(duration),"m"(stamp),"m"(time) : "st","st(1)","cc");
    expired=e;return r;
}
float bleed(float hp,float duration) {
    float r;const float thirty=30;
    asm volatile("flds %1; fmuls %2; fdivrs %3; fstps %0" : "=m"(r) : "m"(thirty),"m"(duration),"m"(hp) : "st");return r;
}
float normalScale(double radius,long double logarithm) {
    long double q;const float minusTwo=-2;
    asm volatile("fldt %1; fmuls %2; fdivl %3; fstpt %0" : "=m"(q) : "m"(logarithm),"m"(minusTwo),"m"(radius) : "st");
    return narrow(root(q,true));
}
bool gasRadius(float radius,long double squared,bool near) {
    unsigned char r;const float five=5;
    // 080F6F3E..080F6F4A / 080F6F77..080F6F7D: JBE includes unordered.
    asm volatile("fldt %2; flds %1; fmul %%st(0),%%st; test %3,%3; jz 1f; fmuls %4;"
        "1: fucomip %%st(1),%%st; fstp %%st(0); seta %0"
        : "=qm"(r) : "m"(radius),"m"(squared),"r"(int(near)),"m"(five) : "st","st(1)","cc");return r;
}
float product(float a,float b) {
    float r;
    // 080F743D..080F744A / 081BA9BA..081BA9C3.
    asm volatile("flds %1; fmuls %2; fstps %0" : "=m"(r) : "m"(a),"m"(b) : "st");return r;
}
float nightTimer(float value,float dt) {
    // 080F7784..080F778D: JBE skips the subtraction for unordered too.
    asm volatile("fldz; flds %0; fucomi %%st(1),%%st; fstp %%st(1); jbe 1f;"
        "fsubs %1; fstps %0; jmp 2f; 1: fstp %%st(0); 2:"
        : "+m"(value) : "m"(dt) : "st","st(1)","cc");return value;
}
float clockStore(double time) {
    float r; // 080F784D: second exact-time call's binary64 value loaded by System.
    asm volatile("fldl %1; fstps %0" : "=m"(r) : "m"(time) : "st");return r;
}
long double wallClock(unsigned long long ticks,unsigned long long frequency) {
    long double r;double n,d;const float two64=18446744073709551616.0f;
    // 083D2479..083D24BE, including the unsigned FILDLL corrections and FSTPLs.
    asm volatile("fildll %3; cmpq $0,%3; jns 1f; fadds %5; 1: fstpl %1;"
        "fldl %1; fildll %4; cmpq $0,%4; jns 2f; fadds %5; 2: fstpl %2;"
        "fldl %2; fdivrp; fstpt %0"
        : "=m"(r),"=m"(n),"=m"(d) : "m"(ticks),"m"(frequency),"m"(two64) : "st","st(1)","cc");return r;
}
bool limitedAmmo(float stock,int requested) {
    unsigned char r;float converted;
    // 081B9E27..081B9E3E: compare stock against SSE's int-to-float result.
    asm volatile("cvtsi2ss %3,%%xmm0; movss %%xmm0,%1; flds %1; flds %2;"
        "fucomi %%st(1),%%st; fstp %%st(1); fstp %%st(0); setbe %0"
        : "=qm"(r),"=m"(converted) : "m"(stock),"r"(requested) : "st","st(1)","xmm0","cc");return r;
}
unsigned ammoRequest(float stock) {
    std::int64_t converted;unsigned short cw,trunc;
    // 081B9EA0..081B9EBA: FISTPLL with truncation, then EAX reads only the low word.
    asm volatile("fnstcw %1; movw %1,%%ax; orw $0xc00,%%ax; movw %%ax,%2;"
        "flds %3; fldcw %2; fistpll %0; fldcw %1"
        : "=m"(converted),"=m"(cw),"=m"(trunc) : "m"(stock) : "st","ax","cc");
    return static_cast<unsigned>(converted);
}
bool limitedRepair(float stock,float rate) {
    unsigned char r;
    // 081BA05F..081BA069: JBE includes unordered.
    asm volatile("flds %2; flds %1; fucomip %%st(1),%%st; fstp %%st(0); setbe %0"
        : "=qm"(r) : "m"(stock),"m"(rate) : "st","st(1)","cc");return r;
}
float repairStock(float stock,int spent) {
    float r,converted;
    // 081BA0DE..081BA0F7: SSE integer conversion before the x87 subtraction/store.
    asm volatile("cvtsi2ss %3,%%xmm0; movss %%xmm0,%1; flds %1; fsubrs %2; fstps %0"
        : "=m"(r),"=m"(converted) : "m"(stock),"r"(spent) : "st","xmm0");return r;
}
bool obstruction(float value) {
    unsigned char r;const float epsilon=FLT_EPSILON;
    // 083F329C..083F32A6: JAE does not start wind for unordered obstruction.
    asm volatile("flds %1; flds %2; fucomip %%st(1),%%st; fstp %%st(0); setae %0"
        : "=qm"(r) : "m"(value),"m"(epsilon) : "st","st(1)","cc");return r;
}
bool slowSound(float value) {
    unsigned char r;const float tenth=.1f;
    // 083F33AF..083F33BE: JBE selects the movement arm on unordered speed.
    asm volatile("flds %2; flds %1; fxch %%st(1); fucomip %%st(1),%%st; fstp %%st(0); seta %0"
        : "=qm"(r) : "m"(value),"m"(tenth) : "st","st(1)","cc");return r;
}
bool kitAbort(float rate) {
    unsigned char r;const float maximum=.2f;
    // 08186399..081863A7: JBE reaches abort for unordered, equality and greater rates.
    asm volatile("flds %1; flds %2; fucomip %%st(1),%%st; fstp %%st(0); setbe %0"
        : "=qm"(r) : "m"(rate),"m"(maximum) : "st","st(1)","cc");return r;
}
bool upsideDamage(float rate) {
    unsigned char r;const float minimum=.0099999998f;
    // 0821B2B0..0821B2D6: JB reaches damage on unordered as well as a greater rate.
    asm volatile("flds %2; flds %1; fxch %%st(1); fucomip %%st(1),%%st; fstp %%st(0); setb %0"
        : "=qm"(r) : "m"(rate),"m"(minimum) : "st","st(1)","cc");return r;
}
#endif
}
int main() {
#if defined(__i386__) || defined(__x86_64__)
    const char* names[]={"gas and blur","night vision","spawner geometry","depot regeneration","depot reload","depot repair","object distance","spawner stepping","normalization","target motion","close shake","effect arithmetic","armor arithmetic","normal random scale","collision vertex","soldier sweep","bone blend","bone projection","bone translation","sound load","audio value","engine noise","engine sway","sound phase","gas radii and damage","depot branch decisions","sound and damage decisions","wall clock quotient"};
    for(unsigned group=0;group<sizeof(names)/sizeof(*names);++group) {
        std::fflush(nullptr);const pid_t child=fork();if(child<0)return 2;
        if(!child) {
            for(int rounding : {FE_TONEAREST,FE_UPWARD,FE_DOWNWARD,FE_TOWARDZERO}) {
                const unsigned before=failures;
                std::fesetround(rounding);
                // Exhaust all 8^4 edge tuples before the random corpus. Every scalar
                // operand, including divisors, maxima, rates and current stocks, varies independently.
                for(unsigned i=0;i<8096;++i) {
                    float a=sample(),b=sample(),c=sample(),d=sample();
                    if(i<4096) { const float edges[]={0,-0.0f,INFINITY,-INFINITY,NAN,.1f,1.00000011920928955078125f,FLT_MIN};
                        a=edges[i&7];b=edges[(i>>3)&7];c=edges[(i>>6)&7];d=edges[(i>>9)&7]; }
                    const Vec3 x={a,b,c},y={c,d,b};
                    switch(group) {
                    case 0: {
                        require(same(actual::gasDistanceSquared(a,b,c),sum(a,b,c)),"080F6F1D gas sum");
                        float timer=a,expected=a;const auto live=actual::decay(timer,b);const auto ref=decay(expected,b);
                        require(same(timer,expected)&&same(live,ref),"080F71F2 live decay");
                        require(same(actual::blur(live,c),quotient(ref,c)),"080F7207 live blur");break;
                    }
                    case 1: {
                        const double time=static_cast<double>(a)+.1;
                        require(actual::refreshNightVision(time,b)==refresh(time,b),"080F7766 clock compare");
                        require(same(actual::nightVisionStamp(time),clockStore(time)),"080F784D clock float store");
                        float timer=a;
                        actual::nightVisionTimer(timer,b);
                        require(same(timer,nightTimer(a,b)),"080F7784 night timer branch and decrement");break;
                    }
                    case 2: {
                        Vec3 delta;const float expected=static_cast<float>(distance(x,y,&delta));Vec3 actualDelta;
                        require(same(actual::spawnerDistance(x,y,actualDelta),expected),"08190813 stored root");
                        require(same(delta.x,actualDelta.x)&&same(delta.y,actualDelta.y)&&same(delta.z,actualDelta.z),"081907F6 delta stores");
                        const long double height=wideDifference(c,d);
                        require(actual::terrainSnap(a,b,height)==terrainSnap(a,b,height),"081902EB live terrain comparison");
                        const Vec3 scaled=actual::scale(x,d),expectedScale=scale(x,d);
                        require(same(scaled.x,expectedScale.x)&&same(scaled.y,expectedScale.y)&&same(scaled.z,expectedScale.z),"08190133 snap vector scale stores");break;
                    }
                    case 3:
                        require(same(actual::regenerate(a,b,c,d),regenerate(a,b,c,d,false)),"081BA79E stock regeneration");
                        require(same(actual::regenerateHealth(a,b,c,d),regenerate(a,b,c,d,true)),"081BA9A2 health regeneration");
                        require(actual::depotAmount(a,b)==amount(a,b),"081BA826 count conversion");
                        require(same(actual::depotTime(a,static_cast<int>(seed),b),depotTime(a,static_cast<int>(seed),b)),"081BA85C timer accumulation");break;
                    case 4:
                        for(bool limited : {false,true}) require(same(actual::ammoLeft(a,static_cast<int>(seed),seed^0xffffffffu,limited),ammoLeft(a,static_cast<int>(seed),seed^0xffffffffu,limited)),"081B9E7F/081B9EE2 reload stock");break;
                    case 5: require(actual::repairLeftover(a,b,c)==leftover(a,b,c),"081BA085 repair leftover");require(actual::repairUsed(a,static_cast<int>(seed))==used(a,static_cast<int>(seed)),"081BA0BA repair used");break;
                    case 6: require(same(actual::distance(x,y),distance(x,y)),"081BA3A1/081C5399 live distance");break;
                    case 7: {
                        const auto s=actual::step(a,static_cast<int>(seed),int(i));const auto ref=step(a,static_cast<int>(seed),int(i));
                        require(same(s,ref),"08190AEE live step");const Vec3 r=actual::advance(x,y,s),e=advance(x,y,ref);
                        require(same(r.x,e.x)&&same(r.y,e.y)&&same(r.z,e.z),"08190B16 live step products");break;
                    }
                    case 8: {
                        Vec3 r=x,e=normalize(x,a,b,c);actual::normalize(r);
                        require(same(r.x,e.x)&&same(r.y,e.y)&&same(r.z,e.z),"08190847 normalization");
                        const long double dx=wideDifference(y.x,x.x),dy=wideDifference(y.y,x.y),dz=wideDifference(y.z,x.z);
                        Vec3 stored={narrow(dx),narrow(dy),narrow(dz)};e=normalize(stored,dx,dy,dz);actual::targetDirection(r,y,x);
                        require(same(r.x,e.x)&&same(r.y,e.y)&&same(r.z,e.z),"081C79CF live normalization");break;
                    }
                    case 9: {
                        require(same(actual::targetRotation(a,b,c,d),rotation(a,b,c,d)),"081C765D angle wraps");
                        Vec3 r=x,e=x;const bool rb=actual::targetTranslation(r,y,{.1f,.2f,.3f},c,d),eb=translation(e,y,{.1f,.2f,.3f},c,d);
                        require(rb==eb&&same(r.x,e.x)&&same(r.y,e.y)&&same(r.z,e.z),"081C745A moving target");
                        if(i==0) {
                            Vec3 moving{0,0,0};
                            require(!actual::targetTranslation(moving,{1,2,3},{NAN,0,0},1,1)
                                &&std::isnan(moving.x)&&moving.y==0&&moving.z==0,
                                "081C7537 unordered continues movement");
                        }
                        break;
                    }
                    case 10: {
                        // Independent distance coordinates, range and current value at each axis.
                        for(unsigned axis=0;axis<3;++axis) {
                            const Vec3 own={axis==0?a:0,axis==1?a:0,axis==2?a:0};
                            const Vec3 other={axis==0?b:0,axis==1?b:0,axis==2?b:0};
                            float r=d,e=d;actual::closeShake(r,own,other,c);shake(e,own,other,c);
                            require(same(r,e),"081DC698 vehicle shake range/current edges");
                        }
                        float r=d,e=d;actual::closeShake(r,x,y,c);shake(e,x,y,c);require(same(r,e),"081DC698 vehicle shake");break;
                    }
                    case 11: {
                        require(same(actual::effectIntensity(a),intensity(a)),"081FB1A6 intensity clamp");
                        require(same(actual::effectSpeed(x),narrow(root(root(sum(a,b,c))))),"081FA169 fourth root");
                        require(same(actual::effectForward(x,y),forward(x,y)),"081FB295 forward dot stores");
                        for(unsigned n=0;n<6;++n) {
                            float factors[6]={.7f,.1f,.3f,.4f,.6f,.9f};factors[n]=a;factors[(n+1)%6]=b;
                            require(same(actual::effectScale(c,d,factors),effectScale(c,d,factors)),"081FB744 range scaling");
                        }break;
                    }
                    case 12: {
                        require(actual::damagePercent(a,b)==percent(a,b),"08219F6E percentage stores");
                        require(actual::after(a,b,c)==after(a,b,c),"0821CA1D live deadline");
                        require(same(actual::waterCheckTime(a,static_cast<int>(seed)),jitter(a,static_cast<int>(seed))),"0821CAC1 water jitter");
                        bool re,ee;const float r=actual::wreckRemaining(a,b,c,re),e=wreckRemaining(a,b,c,ee);
                        require(re==ee&&same(r,e),"0821C5AD wreck expiry");
                        require(same(actual::wreckBleed(a,b),bleed(a,b)),"0821C646 wreck bleed");
                        require(actual::upsideDown(x,y)==upsideDown(x,y),"0821B3F3 live upside-down dot");break;
                    }
                    case 13: {
                        const double radius=static_cast<double>(a)+.1;
                        const long double logarithm=wideDifference(b,c);
                        require(same(actual::normalScale(radius,logarithm),normalScale(radius,logarithm)),"08166EFE normal scale and fallback");break;
                    }
                    case 14: {const float v[3]={y.x,y.y,y.z};require(same(actual::vertexComponent(a,b,c,v),vertex(a,b,c,y)),"0831C280 live vertex products");break;}
                    case 15: {
                        for(bool extend:{false,true}) {
                            Vec3 center,delta,expectedCenter,expectedDelta;actual::soldierSweep(d,x,extend,center,delta);sweep(d,x,extend,expectedCenter,expectedDelta);
                            require(same(delta.y,expectedDelta.y)&&same(center.x,expectedCenter.x)&&same(center.y,expectedCenter.y)&&same(center.z,expectedCenter.z),"0831C6BA live swept sphere");
                        }break;
                    }
                    case 16: require(same(dice::anim::bone_tick_arithmetic::blend(a,b,c),boneBlend(a,b,c)),"0834ED05 bone position blend");break;
                    case 17: {
                        namespace bone=dice::anim::bone_tick_arithmetic;
                        require(same(bone::segment(x,y),distance(y,x)),"0834C290 live segment root");
                        for(bool stored:{false,true}) {
                            const long double dx=wideDifference(x.x,y.x),dy=wideDifference(x.y,y.y),dz=wideDifference(x.z,y.z);
                            long double expectedLength=root(sum(.1f,.2f,.3f));bf2x87::Real actualLength=expectedLength;
                            Vec3 n=normalize({narrow(dx),narrow(dy),narrow(dz)},dx,dy,dz,stored,&expectedLength);
                            Vec3 e=advance(y,n,expectedLength),r=bone::project(x,y,actualLength,stored);
                            require(same(actualLength,expectedLength)&&same(r.x,e.x)&&same(r.y,e.y)&&same(r.z,e.z),"0834C303 live IK projection");
                        }break;
                    }
                    case 18: require(same(dice::anim::bone_tick_arithmetic::translation(a,b,c,y.x,y.y,y.z,d),boneTranslation(x,y,d)),"0834C765 IK translation products");break;
                    case 19: {
                        for(bool on:{false,true}) {float r=a,e=a,r1,r2,e1,e2;
                            dice::hfe::sound_tick_arithmetic::load(r,r1,r2,on,b);soundLoad(e,e1,e2,on,b);
                            require(same(r,e)&&same(r1,e1)&&same(r2,e2),"083F1BA8 live load evaluator");}break;
                    }
                    case 20: {
                        long double v;const float scale=1.1f;
                        asm volatile("flds %1; fdivs %2; fstpt %0" : "=m"(v) : "m"(a),"m"(scale) : "st");
                        require(same(dice::hfe::sound_tick_arithmetic::audioValue(a),intensity(v)),"083F1BFA audio clamp");
                        require(same(dice::hfe::sound_tick_arithmetic::legacyValue(a),std::fabs(quotient(a,1.2f))),"083F1C9C legacy RPM store");break;
                    }
                    case 21: {
                        namespace sound=dice::hfe::sound_tick_arithmetic;const auto r=sound::noise(a,b,c,y);const auto e=soundNoise(a,b,c,y);
                        require(same(r.lower,e.lower)&&same(r.span,e.span)&&same(r.upper,e.upper),"083F2122 noise live range");
                        require(same(sound::noiseValue(r,d),soundDraw(d,e.span,e.lower)),"083F223C noise draw");
                        require(sound::noiseCountdown(r,d)==cvtt(soundDraw(d,e.upper,0)),"083F22E3 noise countdown");break;
                    }
                    case 22: {
                        const int gear=static_cast<int>(seed&0x3fffffffu);namespace sound=dice::hfe::sound_tick_arithmetic;
                        require(same(sound::swayTime(gear,a,b),swayTime(gear,a,b)),"083F2397 sway duration division");
                        for(bool on:{false,true})for(int old:{gear-1,gear+1})require(same(sound::amplitude(gear,old,on,a,b,c),swayAmplitude(gear,old,on,a,b,c)),"083F23F2 sway amplitude stores");break;
                    }
                    case 23: {
                        const int gear=static_cast<int>(seed);namespace sound=dice::hfe::sound_tick_arithmetic;
                        require(same(sound::phase(a,gear,b,c),swayPhase(a,gear,b,c)),"083F2429 sine argument");
                        require(same(sound::speed(x),narrow(root(sum(a,b,c)))),"083F32FF soldier sound speed");
                        require(sound::phase(a,b)==soundPhase(a,b),"083F3390 live animation phase");break;
                    }
                    case 24: {
                        using namespace bf2x87;
                        const auto distance=actual::gasDistanceSquared(a,b,c),radiusSquared=mul(wide(d),wide(d));
                        require(actual::gasNear(radiusSquared,distance)==gasRadius(d,sum(a,b,c),true),"080F6F46 gas near radius JBE");
                        require(actual::gasInside(radiusSquared,distance)==gasRadius(d,sum(a,b,c),false),"080F6F79 gas inside radius JBE");
                        float gas=a;actual::decay(gas,b);
                        require(same(gas,narrow(wideDifference(a,b))),"080F7367 gas decay store");
                        require(same(actual::tickProduct(a,b),product(a,b)),"080F743D gas damage product");
                        require(same(actual::tickProduct(c,d),product(c,d)),"081BA9C3 health to give product");break;
                    }
                    case 25: {
                        using namespace bf2x87;
                        const int requested=static_cast<int>(seed);
                        require(actual::limitedAmmo(a,requested)==limitedAmmo(a,requested),"081B9E3E limited reload JBE");
                        require(lowUInt32(wide(a))==ammoRequest(a),"081B9EB4 FISTPLL low 32 bits");
                        if(i==0) {
                            for(float stock:{-1.0f,2147483648.0f,4294967808.0f,9223372036854775808.0f,INFINITY,NAN}) {
                                require(lowUInt32(wide(stock))==ammoRequest(stock),"081B9EBA FISTPLL overflow and wrap");
                                for(int count:{0,-1,16777217,INT32_MIN,INT32_MAX})
                                    require(actual::limitedAmmo(stock,count)==limitedAmmo(stock,count),"081B9E3E SSE request conversion edges");
                            }
                        }
                        require(actual::limitedRepair(a,b)==limitedRepair(a,b),"081BA069 limited repair JBE");
                        const int spent=actual::repairUsed(b,actual::repairLeftover(b,c,d));
                        require(same(actual::repairStock(a,spent),repairStock(a,spent)),"081BA0F7 final repair stock");break;
                    }
                    case 26: {
                        require(dice::hfe::sound_tick_arithmetic::startWind(a)==obstruction(a),"083F32A6 wind obstruction JAE");
                        require(!dice::hfe::sound_tick_arithmetic::movementArm(a)==slowSound(a),"083F33BE movement speed JBE");
                        require(actual::kitRateMustAbort(a)==kitAbort(a),"081863A7 kit rate unordered abort");
                        require(actual::upsideDamage(a)==upsideDamage(a),"0821B2D6 upside damage JB");break;
                    }
                    case 27: {
                        const unsigned long long ticks=(static_cast<unsigned long long>(seed)<<32)|i;
                        const unsigned long long frequency=(static_cast<unsigned long long>(i)<<32)|seed;
                        const auto r=bf2x87::wallClockQuotient(ticks,frequency);
                        require(same(bf2x87::Real(r),wallClock(ticks,frequency)),"083D24A9 extended clock quotient");
                        require(same(bf2x87::store(r),narrow(wallClock(ticks,frequency))),"083F2421 single clock narrowing");
                        if(i==0) {
                            unsigned differences=0;
                            for(long long offset:{-1LL,1LL}) {
                                const unsigned long long denominator=(1ULL<<39)+offset,numerator=denominator+(1ULL<<15);
                                const auto live=bf2x87::wallClockQuotient(numerator,denominator);
                                const float direct=bf2x87::store(live),ref=narrow(wallClock(numerator,denominator));
                                require(same(direct,ref),"083F2421 double-rounding edge quotient");
                                const double twice=bf2x87::storeDouble(live);
                                if(!same(direct,clockStore(twice)))++differences;
                            }
                            if(rounding==FE_TONEAREST)require(differences>0,"083F2421 corpus distinguishes double rounding");
                        }break;
                    }
                    }
                }
                if(rounding!=FE_TONEAREST) {
                    std::printf("%s matched mode %d diagnostic: %u failures\n",names[group],rounding,failures-before);
                    failures=before;
                }
            }
            std::printf("%s: 8096 nearest instruction tuples, %u failures\n",names[group],failures);std::fflush(nullptr);_exit(failures?1:0);
        }
        int status=0;if(waitpid(child,&status,0)!=child||!WIFEXITED(status)||WEXITSTATUS(status))return 1;
    }
    return 0;
#else
    std::fprintf(stderr,"x87 instruction oracle requires x86\n");return 77;
#endif
}
