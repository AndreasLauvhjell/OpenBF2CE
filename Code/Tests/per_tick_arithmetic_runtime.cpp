// [TEMP] [CHOSEN, not recovered] Numeric-only image checks; no engine services or game entry point.
#include "../BF2/Math/Mat4.h"
#include "../BF2/Physics/DragArithmetic.h"
#include "../BF2/Physics/MomentArithmetic.h"
#include "../BF2/Physics/EngineArithmetic.h"
#include "../BF2/Physics/WingArithmetic.h"
#include "x87_reference/library_policy_oracle.h"
#include "../BF2/Physics/ResponseArithmetic.h"
#include "../BF2/Physics/GeomUtil.h"
#include "../BF2/Math/Intersect.h"
#include "../BF2/Math/Plane3.h"
#include "../BF2/Math/Ray3.h"
#include "../BF2/Math/LocalBoundingBox.h"
#include "response_impulse_oracle.h"
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>

using namespace dice::hfe;
namespace {
int failures;
void check(bool value,const char* name)
{ if (!value) { if (failures<10) std::fprintf(stderr,"FAIL %s\n",name); ++failures; } }
unsigned bits(float x) { unsigned n; std::memcpy(&n,&x,4); return n; }
bool same(float a,float b) { return bits(a)==bits(b); }

#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
// ELF 0x083B75DC..0x083B75F2 and 0x083B6008..0x083B6022.
// Verbatim x87 product association, with the affine translation added before narrowing.
float dot(const float* a,const float* b,bool affine)
{
    float result;
    if (affine) {
        __asm__ volatile("flds 16(%2); fmuls 4(%1); flds (%2); fmuls (%1); faddp; "
            "flds 32(%2); fmuls 8(%1); faddp; fadds 48(%2); fstps %0"
            : "=m"(result) : "r"(a),"r"(b),"m"(*(const float(*)[3])(a)),"m"(*(const float(*)[13])(b)) : "st","st(1)");
    } else {
        __asm__ volatile("flds 16(%2); fmuls 4(%1); flds (%2); fmuls (%1); faddp; "
            "flds 32(%2); fmuls 8(%1); faddp; fstps %0"
            : "=m"(result) : "r"(a),"r"(b),"m"(*(const float(*)[3])(a)),"m"(*(const float(*)[9])(b)) : "st","st(1)");
    }
    return result;
}
// ELF 0x0835F27B..0x0835F28D; denominator remains live for division even with a float test copy.
long double squared(const float* a)
{
    long double result;
    __asm__ volatile("flds 4(%1); fmul %%st(0); flds (%1); fmul %%st(0); faddp; "
        "flds 8(%1); fmul %%st(0); faddp; fstpt %0" : "=m"(result) : "r"(a),"m"(*(const float(*)[3])(a)) : "st","st(1)");
    return result;
}
unsigned state=0x72bd531u;
float sample()
{
    state=state*1664525u+1013904223u;
    unsigned value=(state&0x807fffffu)|((115+(state>>24)%24)<<23);
    float x; std::memcpy(&x,&value,4); return x;
}
// ELF 0835E32C..0835E356/0835E906..0835E910: two products, subtract, optional accumulator.
long double momentOracle(long double a,float b,long double c,float d,float accumulated)
{
    long double result;
    __asm__ volatile("fldt %1; fmuls %2; fldt %3; fmuls %4; fsubrp; fadds %5; fstpt %0"
        : "=m"(result) : "m"(a),"m"(b),"m"(c),"m"(d),"m"(accumulated) : "st","st(1)");
    return result;
}
// ELF 0835E4B9..0835E549/08365392..083653F0: live numerator and division by converted count.
long double meanOracle(float old,float value,int count,bool reciprocal)
{
    float n,next;
    const unsigned wrapped=static_cast<unsigned>(count)+1u;
    int nextCount; std::memcpy(&nextCount,&wrapped,4);
    __asm__ volatile("cvtsi2ss %2, %%xmm0; movss %%xmm0, %0; cvtsi2ss %3, %%xmm0; movss %%xmm0, %1"
        : "=m"(n),"=m"(next) : "m"(count),"m"(nextCount) : "xmm0");
    long double result;
    if (reciprocal)
        __asm__ volatile("flds %1; fmuls %3; fadds %2; fld1; fdivs %4; fmulp; fstpt %0"
            : "=m"(result) : "m"(old),"m"(value),"m"(n),"m"(next) : "st","st(1)");
    else
        __asm__ volatile("flds %1; fmuls %3; fadds %2; fdivs %4; fstpt %0"
            : "=m"(result) : "m"(old),"m"(value),"m"(n),"m"(next) : "st");
    return result;
}
// ELF 08360CDF..08360D2F: only X squared is spilled before all denominator sums.
Vec3 inertiaOracle(float x,float y,float z)
{
    float xx; long double yy,zz;
    __asm__ volatile("flds %3; fmul %%st(0); fstps %0; flds %4; fmul %%st(0); fstpt %1; "
        "flds %5; fmul %%st(0); fstpt %2" : "=m"(xx),"=m"(yy),"=m"(zz) : "m"(x),"m"(y),"m"(z) : "st");
    Vec3 result; const float three=3;
    __asm__ volatile("fldt %1; fldt %2; faddp; fdivrs %3; fstps %0"
        : "=m"(result.x) : "m"(yy),"m"(zz),"m"(three) : "st","st(1)");
    __asm__ volatile("fldt %1; fadds %2; fdivrs %3; fstps %0"
        : "=m"(result.y) : "m"(zz),"m"(xx),"m"(three) : "st");
    __asm__ volatile("fldt %1; fadds %2; fdivrs %3; fstps %0"
        : "=m"(result.z) : "m"(yy),"m"(xx),"m"(three) : "st");
    return result;
}
// ELF 082A2FD0..082A2FE6, using the clamped input. The shipped constants are binary32.
float angleOracle(float input,float maximum,float initial)
{
    if (input < -1) input=-1;
    if (input > 1) input=1;
    const float pi=3.1415927f,full=360;
    float result;
    __asm__ volatile("flds %2; fsubs %3; fmuls %1; fadds %3; fadd %%st(0); fmuls %4; fdivs %5; fstps %0"
        : "=m"(result) : "m"(input),"m"(maximum),"m"(initial),"m"(pi),"m"(full) : "st");
    return result;
}
// ELF 082A3003..082A302F: live step/advanced angle and the two FCMOV selections.
float approachOracle(float wanted,float dt,float angle,float speed)
{
    const float radians=0.01745329238474369f;
    long double step,next;
    __asm__ volatile("flds %1; fmuls %2; fmuls %3; fstpt %0"
        : "=m"(step) : "m"(radians),"m"(speed),"m"(dt) : "st");
    if (angle>wanted) {
        __asm__ volatile("flds %1; fldt %2; fsubrp; fstpt %0"
            : "=m"(next) : "m"(angle),"m"(step) : "st","st(1)");
        return !(wanted>next) ? static_cast<float>(next) : wanted;
    }
    __asm__ volatile("flds %1; fldt %2; faddp; fstpt %0"
        : "=m"(next) : "m"(angle),"m"(step) : "st","st(1)");
    return wanted>next ? static_cast<float>(next) : wanted;
}
// ELF 082ABA69..082ABA91/083A98F2..083A990E: (X squared + Y squared) + Z squared, FSQRT.
long double xyzLengthOracle(long double x,long double y,long double z)
{
    long double result;
    __asm__ volatile("fldt %1; fmul %%st(0); fldt %2; fmul %%st(0); faddp; "
        "fldt %3; fmul %%st(0); faddp; fsqrt; fstpt %0"
        : "=m"(result) : "m"(x),"m"(y),"m"(z) : "st","st(1)");
    return result;
}
// ELF 082ABA93..082ABBC1, arithmetic paths; host ASINF supplies its documented binary32 boundary.
float liftOracle(const Vec3& flow,const Vec3& normal,float scale)
{
    long double speed=xyzLengthOracle(flow.x,flow.y,flow.z),direction[3];
    if (speed==0) return 0;
    float saved[3];
    for (int j=0;j<3;++j)
        __asm__ volatile("fld1; fldt %3; fdivrp; fmuls %2; fsts %0; fstpt %1"
            : "=m"(saved[j]),"=m"(direction[j]) : "m"((&flow.x)[j]),"m"(speed) : "st","st(1)");
    long double dot;
    __asm__ volatile("fldt %1; fmuls %4; fldt %2; fmuls %5; faddp; fldt %3; fmuls %6; faddp; fstpt %0"
        : "=m"(dot) : "m"(direction[0]),"m"(direction[1]),"m"(direction[2]),
          "m"(normal.x),"m"(normal.y),"m"(normal.z) : "st","st(1)");
    long double curve=0;
    if (dot!=0) {
        speed=static_cast<float>(speed);
        if (dot>1) dot=1;
        if (dot< -1) dot=-1;
        if (dot>1) dot=1;
        const long double arcsine=library_policy_oracle::extended(x87ref::Op::Asinf,static_cast<float>(dot));
        const float radiansToDegrees=57.295776f;
        long double degrees;
        __asm__ volatile("fldt %1; fmuls %2; fstpt %0"
            : "=m"(degrees) : "m"(arcsine),"m"(radiansToDegrees) : "st");
        if (std::fabs(static_cast<float>(degrees))<45) {
            const float fortyFive=45,denominator=506.25f;
            if (degrees<0)
                __asm__ volatile("fldt %1; fadds %2; fldt %1; fmulp; fdivs %3; fstpt %0"
                    : "=m"(curve) : "m"(degrees),"m"(fortyFive),"m"(denominator) : "st","st(1)");
            else
                __asm__ volatile("fldt %1; fsubrs %2; fldt %1; fmulp; fdivs %3; fstpt %0"
                    : "=m"(curve) : "m"(degrees),"m"(fortyFive),"m"(denominator) : "st","st(1)");
        }
    }
    const float quarter=0.25f,threeQuarters=0.75f,coefficient=0.0024999999f;
    float result;
    __asm__ volatile("flds %2; fmuls %5; flds %3; fmuls %6; faddp; flds %1; fmuls %4; faddp; "
        "fmuls %9; fldt %7; fmuls %8; faddp; fldt %10; fmul %%st(0), %%st(1); fmulp; fmuls %11; fmuls %12; fstps %0"
        : "=m"(result) : "m"(saved[0]),"m"(saved[1]),"m"(saved[2]),"m"(normal.x),"m"(normal.y),"m"(normal.z),
          "m"(curve),"m"(threeQuarters),"m"(quarter),"m"(speed),"m"(scale),"m"(coefficient) : "st","st(1)");
    return result;
}
void momentChecks()
{
    using namespace dice::hfe::world::moment_arithmetic;
    for (int i=0;i<6000;++i) {
        const Vec3 a{sample(),sample(),sample()},b{sample(),sample(),sample()},old{sample(),sample(),sample()};
        const Vec3 origin{sample(),sample(),sample()};
        const Vector r=difference(a,origin);
        const Vector c=cross(r,b);
        const long double rx=static_cast<long double>(a.x)-origin.x;
        const long double ry=static_cast<long double>(a.y)-origin.y;
        const long double rz=static_cast<long double>(a.z)-origin.z;
        const long double expected[3]={momentOracle(ry,b.z,rz,b.y,old.x),
            momentOracle(rz,b.x,rx,b.z,old.y),momentOracle(rx,b.y,ry,b.x,old.z)};
        Vec3 sum=old; addMoment(sum,c,true);
        for (int j=0;j<3;++j) {
            const float e=std::fabs(j ? static_cast<long double>(static_cast<float>(expected[j])) : expected[j])<0.000001f
                ? 0.0f : static_cast<float>(expected[j]);
            check(same((&sum.x)[j],e),"ELF live moment/difference/addition and X snap");
        }
        const Vec3 inertia=inverseInertia(a.x,a.y,a.z),reference=inertiaOracle(a.x,a.y,a.z);
        for (int j=0;j<3;++j) check(same((&inertia.x)[j],(&reference.x)[j]),"ELF inertia square spill");
        const int count=i%17;
        const Vec3 avg=mean(old,load(a),count),adjust=adjustmentMean(old,a,count);
        for (int j=0;j<3;++j) {
            check(same((&avg.x)[j],static_cast<float>(meanOracle((&old.x)[j],(&a.x)[j],count,true))),"ELF friction mean");
            const long double e=meanOracle((&old.x)[j],(&a.x)[j],count,false);
            const float snapped=std::fabs(j ? e : static_cast<long double>(static_cast<float>(e)))<0.000001f ? 0.0f : static_cast<float>(e);
            check(same((&adjust.x)[j],snapped),"ELF adjustment mean and live Y/Z tests");
        }
        const float input=sample();
        check(same(store(dice::hfe::world::engine_arithmetic::wantedAngle(input,a.x,a.y)),angleOracle(input,a.x,a.y)),
            "ELF doubled angle, pi multiply and 360 divide");
        check(same(store(dice::hfe::world::engine_arithmetic::approachAngle(input,a.x,a.y,a.z)),approachOracle(input,a.x,a.y,a.z)),
            "ELF approach step and live selection");
        float m[16]; for (float& lane:m) lane=sample();
        const Vec3 rest=springRest(m,a,b);
        for (int j=0;j<3;++j) {
            float expectedRest;
            __asm__ volatile("flds (%1); fmuls (%2); flds 16(%1); fmuls 4(%2); faddp; "
                "flds 32(%1); fmuls 8(%2); faddp; fsubrs %3; fstps %0"
                : "=m"(expectedRest) : "r"(m+j),"r"(&a.x),"m"((&b.x)[j]),"m"(*(const float(*)[9])(m+j)),"m"(*(const float(*)[3])(&a.x)) : "st","st(1)");
            check(same((&rest.x)[j],expectedRest),"ELF spring relation minus live matrix product");
        }
    }
    const float nan=std::numeric_limits<float>::quiet_NaN();
    check(adjusted(nan,-2)!=adjusted(nan,-2),"ELF unordered current adjustment stays current");
    check(adjusted(-2,nan)!=adjusted(-2,nan),"ELF unordered incoming adjustment adds");
    check(adjusted(2,3)==3 && adjusted(-2,-3)==-3 && adjusted(-2,3)==1,"ELF adjustment selections");
    check(store(dice::hfe::world::engine_arithmetic::airDensity(nan,wide(100)))!=0,
        "ELF unordered air density remains NaN");
    // ELF 082A170A..082A1727: negative ratio, interior, upper clamp and unordered divisor.
    check(store(dice::hfe::world::engine_arithmetic::airDensity(-1,wide(100)))==1 &&
        store(dice::hfe::world::engine_arithmetic::airDensity(25,wide(100)))==0.75f &&
        store(dice::hfe::world::engine_arithmetic::airDensity(200,wide(100)))==0 &&
        bf2x87::isNaN(dice::hfe::world::engine_arithmetic::airDensity(1,wide(nan))),"ELF density clamp paths");
    check(increment(2147483647)==(-2147483647-1),"ELF friction count wraps at INCL");
    // ELF 0835E48F/08365374 convert the count with SSE; both units use nearest rounding.
    volatile int largeCount=16777217;
    const Vec3 meanWithSseCount=mean({1,1,1},load({0,0,0}),largeCount);
    const Vec3 adjustWithSseCount=adjustmentMean({1,1,1},{0,0,0},largeCount);
    const float expectedMean=static_cast<float>(meanOracle(1,0,largeCount,true));
    const float expectedAdjust=static_cast<float>(meanOracle(1,0,largeCount,false));
    check(same(meanWithSseCount.x,expectedMean) && same(adjustWithSseCount.y,expectedAdjust),
        "ELF count conversion follows MXCSR rather than x87 control word");
    check(wheelAngle(0,0,1)==0 && wheelAngle(3.1415927f,0,1)==-3.1415927f,"ELF wheel boundary wrap");
    check(dice::hfe::world::wing_arithmetic::lift({0,0,0},{0,1,0},1)==wide(0),"ELF zero-airflow lift");
    for (int i=0;i<3000;++i) {
        const Vec3 flow{sample(),sample(),sample()};
        const Vec3 normal{sample()/1000,sample()/1000,sample()/1000};
        const float scale=sample();
        const float actual=store(dice::hfe::world::wing_arithmetic::lift(flow,normal,scale));
        check(same(actual,liftOracle(flow,normal,scale)),"ELF live/stored wing dots and lift association");
    }
    // ELF 083A98E6/083A992A: start/end branches, and 083A9967..083A99DB: interior projection.
    const Vec3 start{0,0,0},end{4,0,0};
    check(store(closestDistance({-1,2,0},&start,&end))==static_cast<float>(xyzLengthOracle(-1,2,0)),
        "ELF segment distance before start");
    check(store(closestDistance({5,2,0},&start,&end))==static_cast<float>(xyzLengthOracle(1,2,0)),"ELF segment distance past end");
    check(store(closestDistance({2,3,0},&start,&end))==3,"ELF segment interior distance");
}
void matrixChecks()
{
    for (int iteration=0; iteration<10000; ++iteration) {
        Mat4 a,b,actual,expected;
        for (int i=0;i<16;++i) { a.m[i]=sample(); b.m[i]=sample(); actual.m[i]=expected.m[i]=sample(); }
        for (int alias=0; alias<3; ++alias) {
            Mat4 left=a,right=b;
            if (alias==1) actual=expected=left;
            if (alias==2) actual=expected=right;
            const Mat4& l=alias==1 ? expected : left;
            const Mat4& r=alias==2 ? expected : right;
            for (int col=0;col<3;++col)
                for (int row=0;row<3;++row) expected.m[row*4+col]=dot(l.m+row*4,r.m+col,false);
            actual.rotMult(alias==1 ? actual : left,alias==2 ? actual : right);
            for (int i=0;i<16;++i) check(same(actual.m[i],expected.m[i]),"ELF rotational multiply, including aliases");
        }
        actual=a; expected=a;
        for (int col=0;col<3;++col)
            for (int row=0;row<4;++row) expected.m[row*4+col]=dot(a.m+row*4,b.m+col,row==3);
        expected.m[3]=expected.m[7]=expected.m[11]=0; expected.m[15]=1;
        actual.mult(a,b);
        for (int i=0;i<16;++i) check(same(actual.m[i],expected.m[i]),"ELF affine multiply");
        // ELF 0x083B5914..0x083B59BA: retain rotation loads, then reload translation per store.
        for (int alias=0;alias<2;++alias) {
            actual=a; expected=a;
            const Mat4& src=alias ? expected : a;
            const float a00=src.m[0]; expected.m[0]=a00;
            const float a10=src.m[4]; expected.m[1]=a10;
            const float a20=src.m[8]; expected.m[2]=a20;
            const float a01=src.m[1]; expected.m[4]=a01;
            const float a11=src.m[5]; expected.m[5]=a11;
            const float a21=src.m[9]; expected.m[6]=a21;
            const float a02=src.m[2]; expected.m[8]=a02;
            const float a12=src.m[6]; expected.m[9]=a12;
            const float a22=src.m[10]; expected.m[10]=a22;
            for (int row=0;row<3;++row) {
                const float lanes[3][3]={{a00,a01,a02},{a10,a11,a12},{a20,a21,a22}};
                float column[9]={}; column[0]=src.m[12]; column[4]=src.m[13]; column[8]=src.m[14];
                expected.m[12+row]=-dot(lanes[row],column,false);
            }
            expected.m[3]=expected.m[7]=expected.m[11]=0; expected.m[15]=1;
            actual.setInverse(alias ? actual : a);
            for (int i=0;i<16;++i) check(same(actual.m[i],expected.m[i]),"ELF inverse, including alias");
        }
    }
}
void projectionChecks()
{
    using namespace dice::hfe::world::drag_arithmetic;
    for (int iteration=0;iteration<10000;++iteration) {
        const float axis[3]={sample(),sample(),sample()};
        const Vec3 v{sample(),sample(),sample()};
        const long double denom=::squared(axis);
        const long double numerator=static_cast<long double>(v.y)*axis[1]+static_cast<long double>(v.x)*axis[0]
            +static_cast<long double>(v.z)*axis[2];
        for (bool stored : {false,true}) {
            const long double tested=stored ? static_cast<float>(denom) : denom;
            const auto p=project(v,axis,stored);
            const bool nonzero=std::fabs(tested)>0.00000011920929f;
            const long double k=nonzero ? numerator/denom : 0;
            check(same(p.x,nonzero ? static_cast<float>(axis[0]*k) : 0),"ELF projected X");
            check(same(p.y,nonzero ? static_cast<float>(axis[1]*k) : 0),"ELF projected Y");
            check(same(p.z,nonzero ? static_cast<float>(axis[2]*k) : 0),"ELF projected Z");
        }
    }
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const float unorderedAxis[3]={nan,0,0};
    const auto unorderedProjection=project({1,2,3},unorderedAxis,true);
    check(std::isnan(unorderedProjection.x) && std::isnan(unorderedProjection.y)
        && std::isnan(unorderedProjection.z),"ELF unordered axis-length JB enters projection");
    check(clipped(-1,bf2x87::wide(nan))!=clipped(-1,bf2x87::wide(nan)),"ELF negative-speed unordered drag select");
    check(clipped(1,bf2x87::wide(nan))==1,"ELF nonnegative-speed unordered drag select");
    check(clipped(-2,bf2x87::wide(-1))==-1 && clipped(2,bf2x87::wide(1))==1,"ELF drag selects");
}
#endif
}
int main()
{
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
    std::fesetround(FE_TONEAREST);
    unsigned short previous,extended;
    __asm__ volatile("fnstcw %0":"=m"(previous)); extended=(previous&~0x300u)|0x300u;
    __asm__ volatile("fldcw %0"::"m"(extended));
#endif
#if !defined(_MSC_VER) && defined(__x86_64__)
    const unsigned contactInitialState=state;
    for (int i=0;i<1000000;++i) {
        // Verbatim relocated ELF arithmetic supplies every expected result.
        float c[12]={0,0,0,sample(),sample(),sample(),sample(),sample(),sample(),sample(),sample(),sample()};
        float tuning[9]={std::fabs(sample()),1,1,1000,0,0.001f,1,-0.0f,FLT_EPSILON};
        Vec3 expected;
        bf2ContactImpulseOracle(c,tuning,&expected.x);
        const auto actual=world::response_arithmetic::contactImpulse({c[6],c[7],c[8]},
            {c[3],c[4],c[5]},c[9],tuning[0],c[10],c[11],tuning[1],tuning[2],tuning[3]);
        check(same(actual.x,expected.x) && same(actual.y,expected.y) && same(actual.z,expected.z),
              "ELF contact impulse instruction oracle");
    }
    for (float speed : {std::numeric_limits<float>::max(),1.0e-37f}) {
        const float w=speed>1 ? 10.0f : 0.0001f;
        float c[12]={0,0,0,0,0,0,speed,0,0,w,0,0};
        float tuning[9]={speed>1 ? 0.01f : 10000.0f,1,1,1000,0,0.001f,1,-0.0f,FLT_EPSILON};
        Vec3 expected;
        std::feclearexcept(FE_ALL_EXCEPT);
        bf2ContactImpulseOracle(c,tuning,&expected.x);
        const int flags=std::fetestexcept(FE_ALL_EXCEPT);
        std::feclearexcept(FE_ALL_EXCEPT);
        const auto actual=world::response_arithmetic::contactImpulse({speed,0,0},{0,0,0},
            w,tuning[0],0,0,1,1,1000);
        check(same(actual.x,expected.x) && same(actual.y,expected.y) && same(actual.z,expected.z) &&
              std::fetestexcept(FE_ALL_EXCEPT)==flags,"ELF contact scratch-store exceptions");
    }
    state=contactInitialState;
#endif
#if DEDICATED && !defined(_MSC_VER)
    {
        using namespace dice::hfe::world::response_arithmetic;
        // ELF 08365D40..08365E5D, 08366520..08366538 and 08365F91..08366099:
        // w=2, inverse=.5, s=2, tangent=0, elasticity=0 -> impulse (2,0,0).
        const Vec3 impulse=contactImpulse({2,0,0},{1,0,0},2,0.5f,0,0,1,1,1000);
        check(impulse.x==2 && impulse.y==0 && impulse.z==0,"ELF normal contact impulse");
        // ELF 083666A0..083666E8: a zero mean normal selects world up.
        Vec3 normal{0,0,0}; wheelNormal(normal);
        check(normal.x==0 && normal.y==1 && normal.z==0,"ELF empty wheel normal");
        // ELF 08366737..083667BA: (.5 - .25) along world up survives both clamps.
        const float axis[3]={0,1,0};
        const Vector adjustment=wheelAdjust({0,0.5f,0},{0,0.25f,0},axis);
        check(store(adjustment.y)==0.25f,"ELF wheel root adjustment projection");
    }
#endif
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
    matrixChecks(); projectionChecks(); momentChecks();
    __asm__ volatile("fldcw %0"::"m"(previous));
#else
    std::puts("x87 differential checks unavailable on this architecture");
#endif
    // ELF 0x083B9840: first normalization failure zeros forward and leaves up untouched.
    Vec3 right{7,8,9},forward{0,0,0},up{0,1,0};
    check(right.makeOrthonormalBasis(forward,up)==-20003 && right.x==7 && forward.x==0 && up.y==1,
        "ELF basis early failure");
    // ELF 0x083B6CBC..0x083B6F88: unit Z selects the Y hint and produces an identity at zero degrees.
    Mat4 rotation=Mat4::getIdentity();
    setRotateAboutLine(rotation,0,{0,0,1});
    for (int i=0;i<16;++i) check(rotation.m[i]==Mat4::getIdentity().m[i],"ELF line rotation at zero degrees");
    // ELF 083B2737..083B279D: plane Y=2 intersects a unit-up ray at (1,2,3).
    Plane3 plane; plane.normal={0,1,0}; plane.d=-2;
    Ray3 ray; ray.origin={1,0,3}; ray.direction={0,1,0};
    Vec3 intersection{7,8,9};
    check(findIntersection(plane,ray,intersection) && intersection.x==1 && intersection.y==2 && intersection.z==3,
          "ELF plane intersection point");
    ray.direction={1,0,0}; intersection={7,8,9};
    check(!findIntersection(plane,ray,intersection) && intersection.y==8,"ELF parallel ray leaves output untouched");
    // ELF 083AAFD0..083AB0ED: normalized Z chooses the X/Z reciprocal branch.
    Vec3 basisX{},basisY{},basisZ{0,0,2};
    world::generateOrthonormalBasis(basisX,basisY,basisZ,false);
    check(basisZ.z==1 && basisX.x==-1 && basisY.y==-1,"ELF normalized Z basis");
    // ELF 083AB0F0..083AB169: Y chooses the Y/Z reciprocal branch.
    basisZ={0,1,0};
    world::generateOrthonormalBasis(basisX,basisY,basisZ,true);
    check(basisX.z==-1 && basisY.x==-1,"ELF Y basis");
    // ELF 083AB075..083AB098 reloads X after each Y lane store.
    basisZ={0,0,1};
    world::generateOrthonormalBasis(basisX,basisX,basisZ,true);
    check(basisX.x==0 && basisX.y==0 && basisX.z==0,"ELF aliased basis output store order");
    // ELF 083AA9DD..083AAD41: parallel and interior nine-region selections.
    float first=-1,second=-1;
    check(static_cast<float>(world::getClosestDistanceBetweenLines({0,0,0},{1,0,0},{0,2,0},{1,2,0},first,second))==2
          && first==0 && second==0,"ELF parallel segment pair");
    check(static_cast<float>(world::getClosestDistanceBetweenLines({0,0,0},{4,0,0},{2,3,-1},{2,3,1},first,second))==3
          && first==0.5f && second==0.5f,"ELF segment interior pair");
    // ELF 083AB4E7..083AB62F: two cylinder roots, then 083ABAFD..083ABB23 point/time stores.
    float times[2]{}; Vec3 points[2]{};
    check(world::getIntersectionOfCapsAndEdgeNew({-2,0,0},{4,0,0},{0,-1,0},{0,2,0},0.5f,times,points)==2
          && times[0]==0.375f && times[1]==0.625f && points[0].x==-0.5f && points[1].x==0.5f,
          "ELF capsule cylinder roots and points");
    check(world::getIntersectionOfCapsAndEdgeInternal({0,-2,0},{0,4,0},{0,-1,0},{0,2,0},0.5f,times)==2
          && times[0]==0.125f && times[1]==0.875f,"ELF parallel capsule roots");
    check(world::getIntersectionOfCapsAndEdgeInternal({0,0,0},{1,0,0},{0,0,0},{0,0,0},1,times)==0,
          "ELF zero-length capsule edge");
    check(world::getIntersectionOfCapsAndEdgeNew({-2,0,0},{4,0,0},{0,-1,0},{0,2,0},0.5f,&points[0].x,points)==2
          && points[0].x==0.375f && points[0].y==0.625f,"ELF aliased points precede times");
    // ELF 083B3B15..083B3B55: the negative X face is the entering face.
    LocalBoundingBox box; box.m_min={-1,-1,-1}; box.m_max={1,1,1};
    ray.origin={-2,0,0}; ray.direction={1,0,0}; Vec3 normal;
    check(box.intersectRay(ray,intersection,&normal) && intersection.x==-1 && normal.x==-1,
          "ELF box entering ray");
    ray.origin={0,0,0};
    check(!box.intersectRay(ray,intersection,&normal),"ELF box interior ray has no entering hit");
    std::printf("per-tick numeric checks: %d failures\n",failures);
    return failures!=0;
}
