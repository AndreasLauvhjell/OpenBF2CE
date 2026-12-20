// [TEMP] [CHOSEN, not recovered] Numeric Math image checks; no engine services.
#include "../BF2/Math/Mat4.h"
#include "../BF2/Math/Mat3.h"
#include "../BF2/Math/LocalBoundingBox.h"
#include "../BF2/Math/Quat.h"
#include "../BF2/Math/Plane3.h"
#include "../BF2/Math/Intersect.h"
#include "../BF2/Math/Frustum.h"
#include "quaternion_instruction_oracle.h"
#include "math_query_instruction_oracle.h"
#include "plane_intersection_oracle.h"
#include "box_edge_instruction_oracle.h"
#include "obb_instruction_oracle.h"
#include "x87_reference/library_policy_oracle.h"
#if defined(__x86_64__) && !defined(_MSC_VER)
#include "line_query_instruction_oracles.h"
#include "triangle_instruction_oracle.h"
#endif
#include "retail_seams/triangle_aabb_state.h"
#include "../BF2/Math/TriangleToAABBIntersection.h"
#include <cmath>
#include <cfenv>
#include <cstdio>
#include <cstring>
#include <initializer_list>

using namespace dice::hfe;
namespace {
unsigned bits(float x) { unsigned u; std::memcpy(&u,&x,4); return u; }
bool equal(const Vec3& a,const Vec3& b)
{ return bits(a.x)==bits(b.x) && bits(a.y)==bits(b.y) && bits(a.z)==bits(b.z); }
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
// ELF 083B9852..083B9878 / libaidll.so 0049C2A6..0049C2CF.
long double length(const Vec3& v)
{
    long double result;
    __asm__ volatile("flds (%1); fmul %%st(0); flds 4(%1); fmul %%st(0); faddp; "
        "flds 8(%1); fmul %%st(0); faddp; fstpt %0" : "=m"(result) : "r"(&v),"m"(*(const float(*)[3])(&v)) : "st","st(1)","st(2)","st(3)","st(4)","st(5)","st(6)","st(7)");
    return result;
}
// ELF 083B9996..083B99FF / libaidll.so 0049C3E8..0049C436.
long double cross(Vec3& out,const Vec3& a,const Vec3& b)
{
    long double x,y,z;
    __asm__ volatile("flds 4(%1); fmuls 8(%2); flds 8(%1); fmuls 4(%2); fsubrp; fstpt %0"
        : "=m"(x) : "r"(&a),"r"(&b),"m"(*(const float(*)[3])(&a)),"m"(*(const float(*)[3])(&b)) : "st","st(1)","st(2)","st(3)","st(4)","st(5)","st(6)","st(7)");
    __asm__ volatile("flds 8(%1); fmuls (%2); flds (%1); fmuls 8(%2); fsubrp; fstpt %0"
        : "=m"(y) : "r"(&a),"r"(&b),"m"(*(const float(*)[3])(&a)),"m"(*(const float(*)[3])(&b)) : "st","st(1)","st(2)","st(3)","st(4)","st(5)","st(6)","st(7)");
    __asm__ volatile("flds (%1); fmuls 4(%2); flds 4(%1); fmuls (%2); fsubrp; fstpt %0"
        : "=m"(z) : "r"(&a),"r"(&b),"m"(*(const float(*)[3])(&a)),"m"(*(const float(*)[3])(&b)) : "st","st(1)","st(2)","st(3)","st(4)","st(5)","st(6)","st(7)");
    out={static_cast<float>(x),static_cast<float>(y),static_cast<float>(z)};
    return (x*x+y*y)+z*z;
}
bool normalize(Vec3& v,long double sq,bool liveDifference,bool ai)
{
    // Server 083B9878..083B98A3 stores sq-1; AI 0049C2D1..0049C2F3
    // instead stores sq for the magnitude test. The up rebuild keeps both live.
    long double d=sq-1;
    if (!ai && !liveDifference) d=static_cast<float>(d);
    if (std::fabs(d)<0x1p-23L) return true;
    const long double tested=ai && !liveDifference ? static_cast<float>(sq) : sq;
    if (std::fabs(tested)<0x1p-23L) return false;
    long double inverse;
    __asm__ volatile("fldt %1; fsqrt; fld1; fdivp; fstpt %0"
        : "=m"(inverse) : "m"(sq) : "st","st(1)","st(2)","st(3)","st(4)","st(5)","st(6)","st(7)");
    v={static_cast<float>(v.x*inverse),static_cast<float>(v.y*inverse),static_cast<float>(v.z*inverse)};
    return true;
}
// ELF 083FB1DA..083FB1F0 and AI 0036BF1A..0036BF30. The XY/YZ
// functions use the same instruction sequence with their selected lane offsets.
long double coordinateSquareOracle(float a,float b,float c,float d)
{
    const float values[]={a,b,c,d}; long double result;
    __asm__ volatile("flds 4(%1); fsubrs (%1); fmul %%st(0); "
        "flds 12(%1); fsubrs 8(%1); fmul %%st(0); faddp; fstpt %0"
        : "=m"(result) : "r"(values),"m"(*(const float(*)[4])(values)) : "st","st(1)");
    return result;
}
long double coordinateRootOracle(long double square)
{
    long double result;
    // ELF 083FB1A8..083FB1B2 / AI 0036BEE6..0036BEF0, finite-root arm.
    __asm__ volatile("fldt %1; fsqrt; fstpt %0" : "=m"(result) : "m"(square) : "st");
    return result;
}
// ELF 083FB533..083FB568 / AI 0036C2FF..0036C338; numerator blocks use
// the same difference/product/subtraction instructions with their own lane loads.
long double productDifferenceOracle(const float* v)
{
    long double result;
    __asm__ volatile("flds (%1); fsubs 4(%1); flds 8(%1); fsubs 12(%1); fmulp; "
        "flds 16(%1); fsubs 20(%1); flds 24(%1); fsubs 28(%1); fmulp; fsubrp; fstpt %0"
        : "=m"(result) : "r"(v),"m"(*(const float(*)[8])(v)) : "st","st(1)","st(2)");
    return result;
}
float quotientOracle(long double numerator,long double denominator)
{
    float result;
    __asm__ volatile("fldt %1; fldt %2; .byte 0xde,0xf9; fstps %0"
        : "=m"(result) : "m"(numerator),"m"(denominator) : "st","st(1)");
    return result;
}
bool lineOracle(const Vec2& a,const Vec2& b,const Vec2& c,const Vec2& d,float& t,float& s)
{
    const float denominatorValues[]={b.x,a.x,d.y,c.y,d.x,c.x,b.y,a.y};
    const long double denominator=productDifferenceOracle(denominatorValues);
    if (denominator==0) return false;
    const float firstValues[]={a.y,c.y,d.x,c.x,d.y,c.y,a.x,c.x};
    t=quotientOracle(productDifferenceOracle(firstValues),denominator);
    // ELF 083FB59A..083FB5BF / AI 0036C36A..0036C38F reload after t's store.
    const float secondValues[]={a.y,c.y,b.x,a.x,a.x,c.x,b.y,a.y};
    s=quotientOracle(productDifferenceOracle(secondValues),denominator);
    return true;
}
float boxLaneOracle(float first,float second,bool maximum)
{
    float result;
    if (maximum) {
        // ELF 083F7AFC..083F7B04 / AI 00366D8C..00366D94.
        __asm__ volatile("flds %2; fld %%st(0); fsubs %1; faddp; fstps %0"
            : "=m"(result) : "m"(first),"m"(second) : "st","st(1)");
    } else {
        const float half=0.5f;
        // ELF 083F7B32..083F7B38 / AI 00366DCE..00366DD4.
        __asm__ volatile("flds %2; fadds %1; fmuls %3; fstps %0"
            : "=m"(result) : "m"(first),"m"(second),"m"(half) : "st");
    }
    return result;
}
// ELF 083B8747..083B8755 -> 083B86B1..083B8731: negative linear arm
// negates the second scale before XYZ multiplication, then adds the products.
float negativeQuaternionBlendOracle(float a,float b,float t)
{
    const float one=1; float result;
    __asm__ volatile("flds %3; fsubrs %4; fmuls %1; flds %3; fchs; fmuls %2; faddp; fstps %0"
        : "=m"(result) : "m"(a),"m"(b),"m"(t),"m"(one) : "st","st(1)");
    return result;
}
// ELF 083B88AD..083B891F: lerp subtracts the positive second product.
float quaternionLinearLaneOracle(float a,float b,float t)
{
    const float one=1; float result;
    __asm__ volatile("flds %3; fsubrs %4; fmuls %1; flds %2; fmuls %3; fsubrp; fstps %0"
        : "=m"(result) : "m"(a),"m"(b),"m"(t),"m"(one) : "st","st(1)");
    return result;
}
// ELF 083FB403..083FB422, 083FB473..083FB492 and 083FB4E2..083FB504;
// AI 0036C1A5..0036C1C7, 0036C225..0036C247, 0036C2A7..0036C2C9.
void rotationPairOracle(float& x,float& y,const float& sourceX,const float& sourceY,float cosine,long double sine)
{
    __asm__ volatile("fldt %[s]; flds %[c]; flds %[ix]; flds %[iy]; fxch %%st(1); "
        "fmul %%st(2),%%st; fxch %%st(1); fmul %%st(3),%%st; fsubrp; fstps %[ox]; "
        "fxch %%st(1); fmuls %[ix]; fxch %%st(1); fmuls %[iy]; faddp; fstps %[oy]"
        : [ox] "=m"(x),[oy] "=m"(y)
        : [ix] "m"(sourceX),[iy] "m"(sourceY),[c] "m"(cosine),[s] "m"(sine)
        : "memory","st","st(1)","st(2)","st(3)");
}
int basis(Vec3& right,Vec3& forward,Vec3& up,bool ai)
{
    if (!normalize(forward,length(forward),false,ai)) { forward={0,0,0}; return -20003; }
    if (!normalize(up,length(up),false,ai)) { up={0,0,0}; return -20003; }
    if (!normalize(right,cross(right,forward,up),false,ai)) { right={0,0,0}; return -20003; }
    if (!normalize(up,cross(up,right,forward),true,ai)) up={0,0,0};
    if (!normalize(forward,cross(forward,up,right),false,ai)) { forward={0,0,0}; return -20003; }
    for (Vec3* v : {&right,&forward,&up}) {
        if (std::fabs(v->x)<0x1p-23f) v->x=0;
        if (std::fabs(v->y)<0x1p-23f) v->y=0;
        if (std::fabs(v->z)<0x1p-23f) v->z=0;
    }
    return 0;
}
#endif
}
int main()
{
    int failures=0;
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
    std::fesetround(FE_TONEAREST);
    unsigned short old,extended;
    __asm__ volatile("fnstcw %0":"=m"(old)); extended=(old&~0x300u)|0x300u;
    __asm__ volatile("fldcw %0"::"m"(extended));
    unsigned state=0x4a7923u,divergent=0;
    auto sample=[&]() {
        state=state*1664525u+1013904223u;
        const unsigned u=(state&0x807fffffu)|((120+(state>>24)%12)<<23);
        float x; std::memcpy(&x,&u,4); return x;
    };
    // ELF 083F7A20/083F7AA0; AI 00366CA0/00366D30: JA rejects only
    // ordered outside points. The centre helper stores its computed maximum.
    const float nan=std::numeric_limits<float>::quiet_NaN();
    if (!insideCentreBox({2,2},{0,0},{1,1}) || insideCentreBox({3,1},{0,0},{1,1}) ||
        !insideCentreBox({nan,nan},{0,0},{1,1}) ||
        !insideCornerBox({2,2},{0,0},{2,2}) || insideCornerBox({-1,1},{0,0},{2,2}) ||
        !insideCornerBox({nan,nan},{0,0},{2,2})) ++failures;
    // ELF 083F7B50 / AI 00366DF0: perpendicular crossing changes only the
    // first output; collinear overlap copies both endpoints and sets the flag.
    Vec2 firstPoint{91,92},secondPoint{93,94}; bool overlap=true;
    if (getLineIntersections({0,1},{2,1},{1,0},{1,2},firstPoint,secondPoint,overlap,0,1)!=1 ||
        firstPoint.x!=1 || firstPoint.y!=1 || secondPoint.x!=93 || secondPoint.y!=94 || overlap) ++failures;
    if (getLineIntersections({0,1},{3,1},{1,1},{4,1},firstPoint,secondPoint,overlap,0,0)!=1 ||
        firstPoint.x!=1 || firstPoint.y!=1 || secondPoint.x!=3 || secondPoint.y!=1 || !overlap) ++failures;
    // ELF 083F7CC0 / AI 00366F60: preserve the unusual early Y collapse.
    if (!getBoxIntersections({0,0},{2,2},{-1,-1},{3,3},firstPoint,secondPoint) ||
        firstPoint.x!=0 || secondPoint.x!=2 || firstPoint.y!=-1 || secondPoint.y!=-1) ++failures;
    // ELF 083FA380..083FA49E / AI 0036AFB0..0036B0CE: two independent
    // arithmetic stores in lane order; the untouched Vec3 coordinate survives.
    Vec2 pair{5,7}; Vec3 triple{2,3,4};
    addVec3ToVec2XZ(triple,pair); if (pair.x!=7 || pair.y!=11) ++failures;
    subVec3ToVec2XZ(triple,pair); if (pair.x!=5 || pair.y!=7) ++failures;
    addVec2ToVec3XZ(pair,triple); if (!equal(triple,{7,3,11})) ++failures;
    subVec2ToVec3XZ(pair,triple); if (!equal(triple,{2,3,4})) ++failures;
    addVec2ToPos3XZ(pair,triple); if (!equal(triple,{7,3,11})) ++failures;
    subVec2ToPos3XZ(pair,triple); if (!equal(triple,{2,3,4})) ++failures;
    const Vec3 destination{11,13,17};
    getVectorToXZ(triple,destination,pair); if (pair.x!=9 || pair.y!=13) ++failures;
    getVectorToXY(triple,destination,pair); if (pair.x!=9 || pair.y!=10) ++failures;
    getVectorToYZ(triple,destination,pair); if (pair.x!=10 || pair.y!=13) ++failures;
#if defined(__x86_64__)
    unsigned edgeCases=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<10000;++i) {
            Vec2 actual[5]={{sample(),sample()},{sample(),sample()},
                            {sample(),sample()},{sample(),sample()},{91,93}};
            Vec2 expected[5]; std::memcpy(expected,actual,sizeof(actual));
            const unsigned output=i%5;
            boxEdgeOracle(expected[0],expected[1],expected[2],expected[3],expected[output]);
            getIntersection(actual[0],actual[1],actual[2],actual[3],actual[output]);
            if (std::memcmp(actual,expected,sizeof(actual))) {
                if (failures<5) std::fprintf(stderr,"box edge mismatch mode=%d case=%u output=%u: %a/%a expected %a/%a\n",
                    mode,i,output,actual[output].x,actual[output].y,expected[output].x,expected[output].y);
                ++failures;
            }
            ++edgeCases;
        }
    }
    std::fesetround(FE_TONEAREST);
    std::printf("Box edge instruction checks: %u cases\n",edgeCases);
    unsigned obbCases=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<10000;++i) {
            LocalBoundingBox first,second;
            first.m_min={-std::fabs(sample()),-std::fabs(sample()),-std::fabs(sample())};
            first.m_max={std::fabs(sample()),std::fabs(sample()),std::fabs(sample())};
            second.m_min={-std::fabs(sample()),-std::fabs(sample()),-std::fabs(sample())};
            second.m_max={std::fabs(sample()),std::fabs(sample()),std::fabs(sample())};
            first.calcRadius(); second.calcRadius();
            Mat4 A,B; for (float& x:A.m) x=sample(); for (float& x:B.m) x=sample();
            if (i%2==0) { A=Mat4::getIdentity(); B=Mat4::getIdentity(); B.m[12]=sample();B.m[13]=sample();B.m[14]=sample(); }
            if (i%4==3) {
                setRotationZXY(A,sample()*12,sample()*17,sample()*19);
                setRotationZXY(B,sample()*23,sample()*29,sample()*31);
                B.m[12]=sample();B.m[13]=sample();B.m[14]=sample();
            }
            const Vec3 grow{sample(),sample(),sample()};
            const bool want=obbInstructionOracle(first,A,second,B,grow);
            const bool got=first.testIntersectWithOBB(A,second,B,grow);
            if (want!=got) {
                if (failures<5) std::fprintf(stderr,"OBB mismatch mode=%d case=%u result=%d/%d\n",mode,i,got,want);
                ++failures;
            }
            ++obbCases;
            if (i%4==3) {
                // Locate the original body's separating boundary, then compare both
                // sides. This drives its float stores and live radius sums at contact.
                B.m[13]=B.m[14]=0;
                float low=0,high=4096;
                for (int search=0;search<32;++search) {
                    B.m[12]=low+(high-low)*0.5f;
                    const bool expected=obbInstructionOracle(first,A,second,B,grow);
                    if (first.testIntersectWithOBB(A,second,B,grow)!=expected) {
                        if (failures<5) std::fprintf(stderr,"OBB contact mismatch mode=%d case=%u search=%d x=%a result=%d\n",mode,i,search,B.m[12],expected);
                        ++failures;
                    }
                    if (expected) low=B.m[12]; else high=B.m[12];
                    ++obbCases;
                }
            }
        }
    }
    std::fesetround(FE_TONEAREST);
    std::printf("OBB instruction checks: %u cases\n",obbCases);
    unsigned spatialCases=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<10000;++i) {
            Vec3 actual[5]={{sample(),sample(),sample()},{sample(),sample(),sample()},
                {sample(),sample(),sample()},{sample(),sample(),sample()},{91,93,95}};
            if (i%4==0) actual[2]=actual[0];
            if (i%4==1) actual[2]=actual[1];
            if (i%4==2) { actual[2]=actual[0]; actual[3]=actual[1]; }
            Vec3 expected[5]; std::memcpy(expected,actual,sizeof(actual));
            const unsigned output=i%5;
            const bool want=lineIntersectionInstructionOracle(expected[0],expected[1],expected[2],expected[3],expected[output]);
            const bool got=lineIntersect(actual[0],actual[1],actual[2],actual[3],actual[output]);
            const bool segmentWant=linePointInstructionOracle(expected[2],expected[0],expected[1]);
            const bool segmentGot=linePointOnSegment(actual[2],actual[0],actual[1]);
            const bool sameWant=sameLineInstructionOracle(expected[0],expected[1],expected[2],expected[3]);
            const bool sameGot=allPointsOnSameLine(actual[0],actual[1],actual[2],actual[3]);
            if (want!=got || std::memcmp(actual,expected,sizeof(actual)) || segmentWant!=segmentGot || sameWant!=sameGot) {
                if (failures<5) std::fprintf(stderr,"spatial line mismatch mode=%d case=%u output=%u hit=%d/%d segment=%d/%d same=%d/%d\n",
                    mode,i,output,got,want,segmentGot,segmentWant,sameGot,sameWant);
                ++failures;
            }
            ++spatialCases;
        }
    }
    std::fesetround(FE_TONEAREST);
    std::printf("Spatial line instruction checks: %u cases\n",spatialCases);
#if !defined(BF2_IMAGE_AIDLL)
    unsigned triangleCases=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<20000;++i) {
            float center[]={sample(),sample(),sample()},half[]={std::fabs(sample()),std::fabs(sample()),std::fabs(sample())};
            float triangle[3][3];
            for (auto& vertex:triangle) for (float& lane:vertex) lane=sample();
            if (i%4==0) for (auto& vertex:triangle) vertex[i%3]=center[i%3]+half[i%3];
            const bool want=triangleInstructionOracle(center,half,triangle);
            const bool got=triangleToAABBIntersection(center,half,triangle);
            if (want!=got) {
                if (failures<5) {
                    std::fprintf(stderr,"triangle mismatch mode=%d case=%u result=%d/%d center=%a,%a,%a half=%a,%a,%a\n",mode,i,got,want,center[0],center[1],center[2],half[0],half[1],half[2]);
                    for (auto& vertex:triangle) std::fprintf(stderr,"  %a,%a,%a\n",vertex[0],vertex[1],vertex[2]);
                }
                ++failures;
            }
            ++triangleCases;
        }
    }
    std::fesetround(FE_TONEAREST);
    std::printf("Triangle SAT instruction checks: %u cases\n",triangleCases);
#endif
    unsigned planeCases=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<10000;++i) {
            Plane3 a,b,c;
            a.normal={sample(),sample(),sample()}; a.d=sample();
            b.normal={sample(),sample(),sample()}; b.d=sample();
            c.normal={sample(),sample(),sample()}; c.d=sample();
            if (!equal(intersect(a,b,c),threePlaneOracle(a,b,c))) ++failures;
            ++planeCases;
        }
    }
    std::fesetround(FE_TONEAREST);
    Plane3 axisX,axisY,axisZ;
    axisX.normal={1,0,0}; axisX.d=-2;
    axisY.normal={0,1,0}; axisY.d=-3;
    axisZ.normal={0,0,1}; axisZ.d=-4;
    if (!equal(intersect(axisX,axisY,axisZ),Vec3{2,3,4})) ++failures;
    // Both images divide by zero for dependent planes; there is no refusal guard.
    const Vec3 singular=intersect(axisX,axisX,axisX);
    if (!std::isnan(singular.x) || !std::isnan(singular.y) || !std::isnan(singular.z)) ++failures;
    std::printf("three-plane instruction cases: %u\n",planeCases);
    unsigned planarCases=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<10000;++i) {
            const Vec2 a{sample(),sample()},b{sample(),sample()},c{sample(),sample()},d{sample(),sample()};
            for (int alias=0;alias<3;++alias) {
                Vec2 actual=a,expected=a;
                float at=9,as=10,et=9,es=10;
                float& actualT=alias==1 ? actual.x : at;
                float& expectedT=alias==1 ? expected.x : et;
                float& actualS=alias==2 ? actualT : as;
                float& expectedS=alias==2 ? expectedT : es;
                const bool want=lineOracle(expected,b,c,d,expectedT,expectedS);
                const bool got=lineIntersect(actual,b,c,d,actualT,actualS);
                if (want!=got || bits(actualT)!=bits(expectedT) || bits(actualS)!=bits(expectedS)) ++failures;
                Vec2 maximum=actual,centre=actual;
                getBoxMaxCorner(actual,b,maximum); getBoxCentre(actual,centre,b);
                if (bits(maximum.x)!=bits(boxLaneOracle(actual.x,b.x,true)) ||
                    bits(maximum.y)!=bits(boxLaneOracle(actual.y,b.y,true)) ||
                    bits(centre.x)!=bits(boxLaneOracle(actual.x,b.x,false)) ||
                    bits(centre.y)!=bits(boxLaneOracle(actual.y,b.y,false))) ++failures;
            }
            ++planarCases;
        }
    }
    std::fesetround(FE_TONEAREST);
    std::printf("Planar line and box instruction cases: %u\n",planarCases);
    // ELF 083FB8D2..083FB900 / AI 0036C739..0036C767 and
    // ELF 083FB96F..083FB9B1 / AI 0036C7F5..0036C837: live dot is -2^-46.
    Vec2 polygon2[]={{0,0},{1,1-0x1p-23f}};
    Vec3 polygon3[]={{0,0,0},{1,0,1-0x1p-23f}};
    if (pointWithinPolygon2d(Vec2{1+0x1p-23f,1},polygon2,2) ||
        pointWithinPolygon2d(Vec3{1+0x1p-23f,0,1},polygon3,2) ||
        !pointWithinPolygon2d(Vec2{0,0},nullptr,0) || !pointWithinPolygon2d(Vec3{0,0,0},nullptr,0)) ++failures;
    Vec2 largeCentre;
    const float largest=std::numeric_limits<float>::max();
    getBoxCentre({largest,largest},largeCentre,{largest,largest});
    if (largeCentre.x!=largest || largeCentre.y!=largest) ++failures;
    // AI 00194566..00194574 stores the signed angle before clearing its sign.
    // The far-quadrant result is halfway between two negative binary32 values.
    const int defaultFailures=failures;
    std::fesetround(FE_DOWNWARD);
    const long double navigationAngle=getSignedDiffAngleToDir({1,0},{-.6f,.8f});
    float savedNavigationAngle,absoluteFirst;
    __asm__ volatile("fldt %2; fstps %0; fldt %2; fabs; fstps %1"
        : "=m"(savedNavigationAngle),"=m"(absoluteFirst) : "m"(navigationAngle) : "st");
    if (!(std::fabs(savedNavigationAngle)>absoluteFirst) ||
        bits(std::fabs(bf2x87::store(navigationAngle)))!=bits(std::fabs(savedNavigationAngle))) ++failures;
    std::fesetround(FE_TONEAREST);
    std::printf("Math navigation downward diagnostic: %d failures\n",failures-defaultFailures);
    failures=defaultFailures;
    unsigned queryCases=0,queryFailures[8]={};
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<10000;++i) {
            Mat3 a,b,expected,actual;
            for (int k=0;k<9;++k) { a.m[k]=sample(); b.m[k]=sample(); }
            // Whole x87 bodies: 083B5040, 083B50E0, 083B51E0 and 083B4FE0.
            // The same arithmetic/store patterns occur at AI 00498870..00498AE6.
            for (int alias=0;alias<3;++alias) {
                expected=actual=a;
                const Mat3& ea=alias==1 ? expected : a;
                const Mat3& eb=alias==2 ? expected : b;
                const Mat3& aa=alias==1 ? actual : a;
                const Mat3& ab=alias==2 ? actual : b;
                matrix3MultOracle(expected,ea,eb); actual.mult(aa,ab);
                if (std::memcmp(&expected,&actual,sizeof(actual))) { ++failures; ++queryFailures[0]; }
                expected=actual=a;
                matrix3FullOracle(expected,ea,eb); actual.fullMult(aa,ab);
                if (std::memcmp(&expected,&actual,sizeof(actual))) { ++failures; ++queryFailures[1]; }
                expected=actual=a;
                matrix3RotationOracle(expected,ea,eb); actual.rotMult(aa,ab);
                if (std::memcmp(&expected,&actual,sizeof(actual))) { ++failures; ++queryFailures[2]; }
                expected=actual=a;
                matrix3InverseOracle(expected,ea); actual.setInverse(aa);
                if (std::memcmp(&expected,&actual,sizeof(actual))) {
                    if (!queryFailures[3]) for (int k=0;k<9;++k) if (bits(expected.m[k])!=bits(actual.m[k]))
                        std::fprintf(stderr,"inverse lane %d mode %d alias %d: %a expected %a\n",k,mode,alias,actual.m[k],expected.m[k]);
                    ++failures; ++queryFailures[3];
                }
            }
            Mat4 left,right;
            for (int k=0;k<16;++k) { left.m[k]=sample(); right.m[k]=sample(); }
            // Whole 083B547D..083B5712, including the first last-column spill chain.
            const Mat4 product=left*right,reference=matrix4ProductOracle(left,right);
            if (std::memcmp(&product,&reference,sizeof(product))) { ++failures; ++queryFailures[4]; }
            Plane3 plane; plane.normal={sample(),sample(),sample()}; plane.d=sample();
            const Plane3 transformed=Plane3::transform(plane,left),wanted=planeTransformOracle(plane,left);
            if (std::memcmp(&transformed,&wanted,sizeof(wanted))) {
                if (!queryFailures[5]) std::fprintf(stderr,"plane mode %d: (%a,%a,%a,%a) expected (%a,%a,%a,%a)\n",mode,
                    transformed.normal.x,transformed.normal.y,transformed.normal.z,transformed.d,wanted.normal.x,wanted.normal.y,wanted.normal.z,wanted.d);
                ++failures; ++queryFailures[5];
            }
            Vec3 input{sample(),sample(),sample()},projection{},target{};
            plane.projectVector(input,projection); planeProjectionOracle(plane,input,target);
            if (!equal(projection,target)) { ++failures; ++queryFailures[6]; }
            projection=target=input;
            plane.projectVector(projection,projection); planeProjectionOracle(plane,target,target);
            if (!equal(projection,target)) { ++failures; ++queryFailures[7]; }
            const float radians=sample();
            // COSF is stored at 083FB3F2/083FB462/083FB4D2; SINF remains live.
            const float cosine=library_policy_oracle::stored(x87ref::Op::ScalarCos,radians);
            const long double sine=library_policy_oracle::extended(x87ref::Op::ScalarSin,radians);
            for (int axis=0;axis<3;++axis) for (int alias=0;alias<2;++alias) {
                Vec3 rotated=input,wanted=input;
                const Vec3& expectedInput=alias ? wanted : input;
                const Vec3& actualInput=alias ? rotated : input;
                if (axis==0) {
                    wanted.z=0;
                    rotationPairOracle(wanted.x,wanted.y,expectedInput.x,expectedInput.y,cosine,sine);
                    rotateXY(actualInput,rotated,radians);
                } else if (axis==1) {
                    wanted.y=0;
                    rotationPairOracle(wanted.x,wanted.z,expectedInput.x,expectedInput.z,cosine,sine);
                    rotateXZ(actualInput,rotated,radians);
                } else {
                    wanted.x=0;
                    rotationPairOracle(wanted.y,wanted.z,expectedInput.y,expectedInput.z,cosine,sine);
                    rotateYZ(actualInput,rotated,radians);
                }
                if (!equal(rotated,wanted)) ++failures;
            }
            ++queryCases;
        }
    }
    std::fesetround(FE_TONEAREST);
    std::printf("Math query instruction checks: %u cases\n",queryCases);
    for (int i=0;i<8;++i) if (queryFailures[i])
        std::fprintf(stderr,"Math query group %d: %u failures\n",i,queryFailures[i]);
    // 083B2A30..083B2A5D / AI 004961B0..004961DF: the squared sum stays live.
    const Vec3 zero{0,0,0},nearSphere{1,0x1p-13f,0};
    // 083FE958..083FE973 consumes 083FB1D0 live. Binary64 repetition rounds
    // this distance to one; the original extended result is strictly below one.
    const Vec3 projectileStart{1,0,0x1p-16f-0x1p-40f},projectilePosition{0x1p-33f,0,0};
    const double doubleX=double(projectileStart.x)-projectilePosition.x;
    const double doubleZ=double(projectileStart.z)-projectilePosition.z;
    if (!(distXZSqr(projectileStart,projectilePosition)<1) || doubleX*doubleX+doubleZ*doubleZ<1) ++failures;
    if (sphereIntersectsAABB(nearSphere,1,zero,zero)) ++failures;
    LocalBoundingBox pointBox;
    if (pointBox.intersectSphere(nearSphere,1)) ++failures;
    // 083B29A7..083B29C3 / AI 00496126..00496142: range tests use live intervals
    // although the outputs have already rounded the entering interval to exactly one.
    const Vec3 rayOrigin{-0x1p-25f,0,0},rayDirection{1+0x1p-23f,1,1};
    const Vec3 minimum{1+0x1p-23f,-10,-10},maximum{2,10,10};
    float nearValue=-1,farValue=-1;
    if (rayIntersectsAABB(rayOrigin,rayDirection,minimum,maximum,nearValue,farValue) || nearValue!=1) ++failures;
    if (rayRadiusIntersectsAABB(rayOrigin,rayDirection,0,minimum,maximum,nearValue,farValue) || nearValue!=1) ++failures;
    // ELF 083B2945..083B2949 / 083B2B65 and AI 004960A5 / 004962E5:
    // FUCOMI/FCMOVBE keeps the first near value when either operand is NaN.
    const Vec3 parallelDirection{0,1,1},parallelMin{0,-1,-1},parallelMax{1,1,1};
    if (rayIntersectsAABB(zero,parallelDirection,parallelMin,parallelMax,nearValue,farValue) ||
        !std::isnan(nearValue) || farValue!=1) ++failures;
    if (rayRadiusIntersectsAABB(zero,parallelDirection,0,parallelMin,parallelMax,nearValue,farValue) ||
        !std::isnan(nearValue) || farValue!=1) ++failures;
    // AI 001EDC9B..001EDCB0 stores a copy while comparing the live distance.
    // AI 0035D42A..0035D435 compares before the best-distance store.
    const CoordinateScalar outsideDistance=distXZSqr({1,0,0x1p-13f},zero);
    if (outsideDistance<=1 || static_cast<float>(outsideDistance)!=1 ||
        static_cast<float>(distXZSqr(projectileStart,projectilePosition))!=1) ++failures;
    // 083B49C3..083B4A72 / AI 00498203..004982B2: live transformed centre.
    Mat4 inverse=Mat4::getIdentity(); inverse.m[0]=1-0x1p-23f;
    // 083B7190..083B7225 / AI 0049AC5E..0049ACF3: live dot, FCHS, store.
    Mat4 basisMatrix;
    calcRotationMatrixFromAllVectors(basisMatrix,{0,0,1},{0,1,0},{1+0x1p-23f,-1,0},{1-0x1p-23f,1,0});
    if (basisMatrix.m[12]!=0x1p-46f || basisMatrix.m[13]!=-1 || basisMatrix.m[15]!=1) ++failures;
    // 083B6FC2..083B6FD8 / AI 0049AA70..0049AA91: refusal leaves output untouched.
    Mat4 projection=Mat4::getIdentity(),saved=projection;
    if (calcProjectionMatrix(projection,1,1,2,1)!=-20000 || std::memcmp(&projection,&saved,sizeof(saved))) ++failures;
    // 083B7002..083B7156 / AI 0049AABB..0049AC0A: general depth and affine constants.
    if (calcProjectionMatrix(projection,0,1,1,2)!=0 || !std::isinf(projection.m[0]) ||
        !std::isinf(projection.m[5]) || projection.m[10]!=2 || projection.m[11]!=1 || projection.m[14]!=-2) ++failures;
    pointBox.m_min={1,-1,-1}; pointBox.m_max={2,1,1};
    const Vec3 centre{1+0x1p-23f,0,0};
    if (pointBox.isInside(centre,zero,inverse) || pointBox.isInside(centre,0,zero,inverse)) ++failures;
    // 083B8360..083B84E0 / AI 0049C020..0049C1CC: nonparallel, parallel, unordered.
    Plane3 plane; plane.normal={1,0,0}; plane.d=-0.5f;
    Vec3 intersection{9,9,9}; bool inside=false;
    if (!plane.intersectLine(zero,{1,0,0},intersection,inside) || !inside || !equal(intersection,{.5f,0,0})) ++failures;
    intersection={9,9,9}; inside=true;
    if (plane.intersectLine(zero,{0,1,0},intersection,inside) || !inside || !equal(intersection,{9,9,9})) ++failures;
    plane.normal.x=std::numeric_limits<float>::quiet_NaN();
    if (!plane.intersectLine(zero,{1,0,0},intersection,inside) || inside || !std::isnan(intersection.x)) ++failures;
    // 083B27E9..083B283D / AI 00495F59..00495FB3: ordered positive rejects;
    // an unordered dot proceeds through all six planes, including invalid outcode selectors.
    Frustum frustum{};
    for (int k=0;k<6;++k) { frustum.m_planes[k].normal={0,0,0}; frustum.m_planes[k].d=0; frustum.m_planeOutcodes[k]=8; }
    if (!intersect(frustum,pointBox)) ++failures;
    frustum.m_planes[2].d=1;
    if (intersect(frustum,pointBox)) ++failures;
    frustum.m_planes[2].d=std::numeric_limits<float>::quiet_NaN();
    if (!intersect(frustum,pointBox)) ++failures;
    // ELF 083B2D33..083B2D9B / AI 00496521..00496586: retain the
    // product (1-u)*(1+u) through cancellation before the point argument store.
    LocalBoundingBox tinyBox;
    tinyBox.m_min=tinyBox.m_max={1-0x1p-23f,1,0};
    Mat4 tinyTransform=Mat4::getIdentity();
    tinyTransform.m[0]=1+0x1p-23f; tinyTransform.m[4]=-1;
    Frustum tinyFrustum{};
    for (int k=0;k<6;++k) { tinyFrustum.m_planes[k].normal={0,0,0}; tinyFrustum.m_planes[k].d=0; }
    tinyFrustum.m_planes[0].normal={-1,0,0};
    if (tinyBox.inside(&tinyFrustum,&tinyTransform,1)) ++failures;
    // ELF 083B8D8E..083B8DC6: the live maximum dot is -u^2,
    // despite its two binary32 terms cancelling when rounded prematurely.
    float planeNormal[]={1+0x1p-23f,1,0},halfSize[]={1-0x1p-23f,0,0};
    if (retail_seam::trianglePlaneBoxOverlap(planeNormal,-1,halfSize)) ++failures;
    // ELF 083B9674..083B96F6: halve the sum before storing the centre;
    // two FLT_MAX coordinates therefore retain a finite centre.
    const Vec3 farPoint{std::numeric_limits<float>::max(),0,0};
    if (!triangleToAABBIntersection(farPoint,farPoint,farPoint,farPoint,farPoint)) ++failures;
    // 083FB6C5..083FB6E6 / AI 0036C4C8..0036C4F3 retain an unordered cosine.
    const Vec2 axis{1,0},nanDirection{std::numeric_limits<float>::quiet_NaN(),0};
    if (!bf2x87::isNaN(getSignedDiffAngleToDir(axis,nanDirection)) ||
        !bf2x87::isNaN(getSignedDiffAngleToDirWithNormal(axis,{0,-1},nanDirection))) ++failures;
    if (!bf2x87::isNaN(getSignedDiffAngleToDirXZ({1,0,0},{nanDirection.x,0,0})) ||
        !bf2x87::isNaN(getSignedDiffAngleToDirYZ({0,1,0},{0,nanDirection.x,0}))) ++failures;
#endif
    for (int i=0;i<10000;++i) {
        Vec3 f{sample(),sample(),sample()},u{sample(),sample(),sample()},r{};
        // sq=2^-23-2^-48+2^-72: the server's live magnitude is below
        // epsilon, while AI's FSTS rounds it to epsilon and normalizes.
        if (i==0) { f={0x1p-12f,0x1.fffffep-13f,0x1p-24f}; u={0,0,1}; }
        Vec3 sf=f,su=u,sr{},af=f,au=u,ar{};
        const int server=basis(sr,sf,su,false),ai=basis(ar,af,au,true);
        divergent+=!equal(sr,ar) || !equal(sf,af) || !equal(su,au) || server!=ai;
        const int actual=r.makeOrthonormalBasis(f,u);
#if defined(BF2_IMAGE_AIDLL)
        if (actual!=ai || !equal(r,ar) || !equal(f,af) || !equal(u,au)) ++failures;
#else
        if (actual!=server || !equal(r,sr) || !equal(f,sf) || !equal(u,su)) ++failures;
#endif
        // Engine ELF 083B5D7C..083B5FA0: full matrix products spill only at outputs.
        Mat4 left,right,product;
        for (int k=0;k<16;++k) { left.m[k]=sample(); right.m[k]=sample(); }
        product.fullMult(left,right);
        for (int column=0;column<4;++column) for (int row=0;row<4;++row) {
            const float* a=&left.m[row*4];
            const float* b=&right.m[column];
            float expected;
            __asm__ volatile("flds 4(%1); fmuls 16(%2); flds (%1); fmuls (%2); faddp; flds 8(%1); fmuls 32(%2); faddp; flds 12(%1); fmuls 48(%2); faddp; fstps %0"
                : "=m"(expected) : "r"(a),"r"(b),"m"(*(const float(*)[4])(a)),"m"(*(const float(*)[13])(b)) : "st","st(1)");
            if (bits(product.m[row*4+column])!=bits(expected)) ++failures;
        }
        Mat3 a,b;
        for (int k=0;k<9;++k) { a.m[k]=sample(); b.m[k]=sample(); }
        const Mat3 answer=a*b;
        // bf2 083B525D..083B5372 / libaidll 00498B13..00498C39.
        for (int row=0;row<3;++row) for (int col=0;col<3;++col) {
            const float* x=a.m+row*3; const float* y=b.m+col;
            float expected;
            __asm__ volatile("flds 4(%1); fmuls 12(%2); flds (%1); fmuls (%2); faddp; "
                "flds 8(%1); fmuls 24(%2); faddp; fstps %0"
                : "=m"(expected) : "r"(x),"r"(y),"m"(*(const float(*)[3])(x)),"m"(*(const float(*)[7])(y)) : "st","st(1)");
            if (bits(answer.m[row*3+col])!=bits(expected)) ++failures;
        }
    }
    if (!divergent) ++failures;
    // ELF 083B5951..083B596F / libaidll.so 00499277..00499297: inverse translation.
    Mat4 source=Mat4::getIdentity(),out;
    source.m[0]=2; source.m[12]=3;
    out.setInverse(source);
    if (out.m[0]!=2 || out.m[12]!=-6 || out.m[15]!=1) ++failures;
    // ELF 083B6120/083B61C0: zero degrees still writes the full identity matrix.
    setRotateXDeg(out,0);
    for (int k=0;k<16;++k) if (out.m[k]!=(k%5==0 ? 1 : 0)) ++failures;
    setRotateYDeg(out,0);
    for (int k=0;k<16;++k) if (out.m[k]!=(k%5==0 ? 1 : 0)) ++failures;
    // ELF 083B4C18..083B4D57: centre sums remain extended through halving.
    LocalBoundingBox box;
    box.m_min={16777216,0,0}; box.m_max={16777218,0,0};
    box.calcRadius();
    if (box.m_centre.x!=16777216 || box.m_radiusFromCentre!=1 || box.m_size.x!=2 || box.m_derivedDataDirty) ++failures;
    // ELF 083B699F..083B69A1 takes the +90 branch on unordered.
    // ELF 083B6300..083B6597 / AI 00499CA0..00499E5D: the zero-angle path
    // writes only the rotation lanes and preserves the affine row/translation.
    out=Mat4::getIdentity(); out.m[3]=2; out.m[7]=3; out.m[11]=4; out.m[12]=5;
    setRotationZXY(out,0,0,0);
    if (out.m[0]!=1 || out.m[5]!=1 || out.m[10]!=1 || out.m[1]!=0 ||
        out.m[2]!=0 || out.m[4]!=0 || out.m[6]!=0 || out.m[8]!=0 || out.m[9]!=0 ||
        out.m[3]!=2 || out.m[7]!=3 || out.m[11]!=4 || out.m[12]!=5) ++failures;
    out=Mat4::getIdentity(); out.m[9]=std::numeric_limits<float>::quiet_NaN();
    float z,x,y; getRotationZXY(out,z,x,y);
    if (z!=0 || x!=90 || y!=0) ++failures;
    unsigned coordinateCases=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<10000;++i) {
            const Vec3 a={sample(),sample(),sample()},b={sample(),sample(),sample()};
            const long double squares[]={coordinateSquareOracle(a.x,b.x,a.y,b.y),
                coordinateSquareOracle(a.x,b.x,a.z,b.z),coordinateSquareOracle(a.y,b.y,a.z,b.z),
                coordinateSquareOracle(a.x,0,a.y,0),coordinateSquareOracle(a.x,0,a.z,0),coordinateSquareOracle(a.y,0,a.z,0)};
            const CoordinateScalar actualSquares[]={distXYSqr(a,b),distXZSqr(a,b),distYZSqr(a,b),
                magnitudeXYSqr(a),magnitudeXZSqr(a),magnitudeYZSqr(a)};
            const CoordinateScalar roots[]={distXY(a,b),distXZ(a,b),distYZ(a,b),magnitudeXY(a),magnitudeXZ(a),magnitudeYZ(a)};
            for (int lane=0;lane<6;++lane) {
                if (actualSquares[lane]!=squares[lane] || roots[lane]!=coordinateRootOracle(squares[lane])) ++failures;
                coordinateCases+=2;
            }
        }
    }
    std::fesetround(FE_TONEAREST);
    // ELF returns ST0 without a binary32 store, including results above FLT_MAX.
    const Vec3 large={std::numeric_limits<float>::max(),0,std::numeric_limits<float>::max()};
    if (!std::isfinite(distXZSqr(large,Vec3{0,0,0})) || !std::isfinite(magnitudeXZ(large))) ++failures;
    std::printf("Coordinate instruction checks: %u scalar cases\n",coordinateCases);
    // ELF 083B7230..083B733D / AI 0049AD00..0049AE29: coincident points
    // restore identity; parallel up exits before copying the eye translation.
    calcLookAtMatrix(out,{2,3,4},{2,3,4},{0,1,0});
    if (std::memcmp(&out,&Mat4::getIdentity(),sizeof(out))) ++failures;
    calcLookAtMatrix(out,{2,3,4},{2,4,4},{0,1,0});
    if (out.m[8]!=0 || out.m[9]!=1 || out.m[10]!=0 || out.m[12]!=0) ++failures;
    calcLookAtMatrix(out,{2,3,4},{2,3,5},{0,1,0});
    if (out.m[0]!=1 || out.m[5]!=1 || out.m[10]!=1 || out.m[12]!=2 || out.m[13]!=3 || out.m[14]!=4) ++failures;
    // ELF 083B57B9..083B581C / 083B5839..083B5882; AI 004990D9..0049913C /
    // 00499159..004991A2: sequential factor reloads include output aliases.
    out=Mat4::getIdentity(); out.m[0]=2; out.m[1]=3; out.m[2]=4; out.m[4]=5;
    out.rotScale(*reinterpret_cast<const Vec3*>(out.m));
    if (out.m[0]!=4 || out.m[4]!=20 || out.m[1]!=9 || out.m[2]!=16 || out.m[15]!=1) ++failures;
    out=Mat4::getIdentity(); out.m[0]=2; out.m[1]=3; out.m[2]=4; out.m[4]=5; out.m[12]=7;
    out.scale(*reinterpret_cast<const Vec3*>(out.m));
    if (out.m[0]!=4 || out.m[4]!=20 || out.m[1]!=9 || out.m[2]!=16 || out.m[12]!=28 || out.m[15]!=1) ++failures;
    // ELF 0816BCA0..0816BD13 / AI 00495DA0..00495E13: ordered bounds
    // comparisons refuse an unordered lane and publish the dirty byte last.
    box.m_min={-1,-2,-3}; box.m_max={1,2,3}; box.m_derivedDataDirty=false;
    box.expand({std::numeric_limits<float>::quiet_NaN(),4,-5});
    if (box.m_min.x!=-1 || box.m_max.x!=1 || box.m_max.y!=4 || box.m_min.z!=-5 || !box.m_derivedDataDirty) ++failures;
    // ELF 0816BC30..0816BC9C: scalar overload has the same ordered updates.
    box.m_min={-1,-2,-3}; box.m_max={1,2,3}; box.m_derivedDataDirty=false;
    box.expand(std::numeric_limits<float>::quiet_NaN(),4,-5);
    if (box.m_min.x!=-1 || box.m_max.x!=1 || box.m_max.y!=4 || box.m_min.z!=-5 || !box.m_derivedDataDirty) ++failures;
    // ELF 083B3207..083B324E / AI 00496A15..00496A5F: cached sizes, ties and unordered.
    box.m_derivedDataDirty=false; box.m_size={2,2,2};
    if (box.getMajorAxis()!=0) ++failures;
    box.m_size={2,3,4};
    if (box.getMajorAxis()!=2) ++failures;
    box.m_size.x=std::numeric_limits<float>::quiet_NaN();
    if (box.getMajorAxis()!=0) ++failures;
#if !defined(BF2_IMAGE_AIDLL) && defined(__x86_64__)
    // ELF 083B8BD0..083B8CBE: replay all instructions, including three selective spills.
    unsigned quaternionCases=0;
    for (int mode : {FE_TONEAREST}) {
        std::fesetround(mode);
        for (unsigned i=0;i<25000;++i) {
            const Quat q={sample(),sample(),sample(),sample()};
            const Mat4 expected=quaternionMatrixOracle(q);
            q.toMat(out);
            if (std::memcmp(&expected,&out,sizeof(out))) ++failures;
            ++quaternionCases;
        }
        const Quat a={1.0f+std::ldexp(1.0f,-23),2,3,4};
        const Quat b={-(1.0f-std::ldexp(1.0f,-23)),-2,-3,-4};
        for (unsigned i=0;i<10000;++i) {
            const float t=sample(); Quat q;
            q.slerp(a,b,t);
            if (bits(q.x)!=bits(negativeQuaternionBlendOracle(a.x,b.x,t)) ||
                bits(q.y)!=bits(negativeQuaternionBlendOracle(a.y,b.y,t)) ||
                bits(q.z)!=bits(negativeQuaternionBlendOracle(a.z,b.z,t))) ++failures;
            q.lerp(a,b,t);
            if (bits(q.x)!=bits(quaternionLinearLaneOracle(a.x,b.x,t)) ||
                bits(q.y)!=bits(quaternionLinearLaneOracle(a.y,b.y,t)) ||
                bits(q.z)!=bits(quaternionLinearLaneOracle(a.z,b.z,t)) ||
                bits(q.w)!=bits(quaternionLinearLaneOracle(a.w,b.w,t))) ++failures;
        }
    }
    std::fesetround(FE_TONEAREST);
    // ELF 083B89C9 and 083B8AC0..083B8BCE: both trace arms and diagonal choices.
    for (int diagonal=0;diagonal<4;++diagonal) {
        Mat4 matrix=Mat4::getIdentity();
        if (diagonal<3) for (int i=0;i<3;++i) matrix.m[5*i]=i==diagonal ? 1 : -1;
        Quat q; q.fromMat(matrix);
        const float* lanes=&q.x;
        for (int i=0;i<4;++i) if (lanes[i]!=(i==diagonal ? 1 : 0)) ++failures;
    }
    // ELF 083B8618/083B8772: unordered dot selects additive linear interpolation.
    Quat first={1,2,3,4},second={5,6,7,std::numeric_limits<float>::quiet_NaN()},q;
    q.slerp(first,second,.5f);
    if (q.x!=3 || q.y!=4 || q.z!=5 || !std::isnan(q.w)) ++failures;
    // ELF 083B887F..083B88AB: W is absent from lerp's sign test.
    first={1,0,0,100}; second={1,0,0,-100};
    q.lerp(first,second,.5f);
    if (q.x!=1 || q.w!=0) ++failures;
    // ELF 083B8A58: unordered length normalizes instead of selecting the identity.
    Mat4 unordered=Mat4::getIdentity(); unordered.m[0]=std::numeric_limits<float>::quiet_NaN();
    q.fromMat(unordered);
    if (!std::isnan(q.x) || !std::isnan(q.y) || !std::isnan(q.z) || !std::isnan(q.w)) ++failures;
    std::printf("Quaternion instruction checks: %u matrix cases\n",quaternionCases);
#endif
    __asm__ volatile("fldcw %0"::"m"(old));
    std::printf("Math image checks: %d failures; %u image-distinguishing cases\n",failures,divergent);
#else
    std::fprintf(stderr,"Math image checks require an x87 instruction oracle\n");
    return 77;
#endif
    return failures!=0;
}
