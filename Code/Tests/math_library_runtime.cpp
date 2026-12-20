// [TEMP] [CHOSEN, not recovered] Independent ELF instruction-width checks.
#include "../BF2/Math/Mat4.h"
#include "../BF2/Math/Quat.h"
#include "../BF2/Math/LocalBoundingBox.h"
#include "../BF2/Math/Ray3.h"
#include "../BF2/Math/Frustum.h"
#include "../BF2/Physics/GeomUtil.h"
#include "../BF2/Physics/CollisionMeshTemplate.h"
#include "../BF2/Physics/CollisionGeometry.h"
#include "../BF2/Game/Objects/Game/CommanderToolsManager.h"
#include "../BF2/Platform/MsvcRand.h"
#include "../BF2/Animation/BoneAnimation/Skeleton.h"
#include "line_distance_reference.h"
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
#include "x87_reference/library_policy_oracle.h"
#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <initializer_list>
#include <cstdint>
#include <sys/wait.h>
#include <unistd.h>

using namespace dice::hfe;
namespace {
unsigned checks=0, failures=0;
unsigned bits(float value) { unsigned result; std::memcpy(&result,&value,4); return result; }
float floatStore(long double value){volatile float result=value;return result;}
long double multiply(long double a,long double b){volatile long double result=a*b;return result;}
long double add(long double a,long double b){volatile long double result=a+b;return result;}
float loaded(float value)
{
    const unsigned original=bits(value);
    if((original&0x7f800000U)==0x7f800000U && (original&0x007fffffU))
    {const unsigned quiet=original|0x00400000U;std::memcpy(&value,&quiet,4);}
    return value;
}
void equal(float actual,float expected,const char* address)
{
    ++checks;
    if(bits(actual)!=bits(expected) && !(std::isnan(actual)&&std::isnan(expected)))
    {
        ++failures;
        std::fprintf(stderr,"%s actual=%a expected=%a\n",address,actual,expected);
    }
}
void check(bool value,const char* address)
{
    ++checks;if(!value){++failures;std::fprintf(stderr,"%s\n",address);}
}
#if !defined(BF2_IMAGE_AIDLL)
long double referenceRoot(long double value);
void skeletonIk()
{
    using dice::anim::Skeleton;
    for(int mode:{FE_TONEAREST})
      for(int effector:{3,4})for(const Vec3& target:{Vec3{0,3,0},Vec3{0,2.7f,.3f},Vec3{.1234567f,2.34567f,-.37f}})
    {
        std::fesetround(mode);Skeleton skeleton;Skeleton::Bone bones[5];Mat4 matrices[5];
        for(unsigned i=0;i<5;++i){matrices[i]=Mat4::getIdentity();matrices[i].m[13]=float(i);bones[i].m_transform.m[13]=1;}
        const Mat4 initialChild=matrices[4];
        // [TEMP] Borrow only the arrays read by this arithmetic path, and
        // clear both borrowed pointers before the real destructor runs.
        struct BorrowedRig {
            Skeleton& value;
            BorrowedRig(Skeleton& s,Skeleton::Bone* b,Mat4* m):value(s){s.m_bones=b;s.m_transforms=m;s.m_boneCount=5;}
            ~BorrowedRig(){value.m_bones=nullptr;value.m_transforms=nullptr;}
        } borrowed(skeleton,bones,matrices);
        Skeleton::IkHandle handle;handle.m_target={1,0,0};handle.m_transform=Mat4::getIdentity();
        handle.m_transform.m[12]=target.x;handle.m_transform.m[13]=target.y;handle.m_transform.m[14]=target.z;
        handle.m_boneIndex=3;handle.m_effectorBoneIndex=effector;
        const int result=skeleton.applyIkSolver(handle);
        check(result==effector,"0834CB49 IK returns the selected effector index");
        for(unsigned i=0;i<16;++i)equal(matrices[effector].m[i],handle.m_transform.m[i],"0834CAEB..0834CB46 requested effector matrix publication");
        equal(matrices[0].m[12],0,"0834C5C0 rotation retains start X");equal(matrices[0].m[13],0,"0834C5C0 rotation retains start Y");equal(matrices[0].m[14],0,"0834C5C0 rotation retains start Z");
        if(effector==3)for(unsigned i=0;i<16;++i)equal(matrices[4].m[i],initialChild.m[i],"0834CC53 direct-effector branch leaves its child untouched");
    }
}
void lookAtMatrix()
{
    const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
    const Vec3 values[]={{0,0,0},{1,0,0},{0,1,0},{.13f,.37f,1.17f},{0x1p-149f,0,0},
        {1e30f,-1e30f,.13f},{nan,0,1},{inf,1,0}};
    const int aliases[][3]={{-1,-1,-1},{0,-1,-1},{-1,4,-1},{-1,-1,8},
        {12,0,4},{4,4,4},{8,12,0},{0,8,12},{11,-1,-1},{-1,-1,1}};
    for(int mode:{FE_TONEAREST})
      for(const auto& mapping:aliases)for(const Vec3& eye:values)for(const Vec3& target:values)for(const Vec3& up:values)
    {
        std::fesetround(mode);Mat4 matrix;
        for(unsigned i=0;i<16;++i)matrix.m[i]=floatStore(multiply(i+1,.13f));
        const Vec3 inputs[]={eye,target,up};
        const Mat4 expected=line_distance_reference::lookAt(matrix,inputs,mapping[0],mapping[1],mapping[2]);
        const Vec3* references[3];
        for(unsigned i=0;i<3;++i)references[i]=mapping[i]<0?&inputs[i]:reinterpret_cast<const Vec3*>(&matrix.m[mapping[i]]);
        calcLookAtMatrix(matrix,*references[0],*references[1],*references[2]);
        for(unsigned i=0;i<16;++i)equal(matrix.m[i],expected.m[i],"083B7230 look-at matrix instruction oracle");
    }
}
void boxDerivedData()
{
    const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
    const Vec3 values[]={{0,0,0},{-1,-1,-1},{.13f,.37f,1.17f},{1e30f,-1e30f,.13f},
        {0x1p-149f,0,0},{nan,1,0},{inf,-1,0}};
    for(int mode:{FE_TONEAREST})for(const Vec3& low:values)for(const Vec3& high:values)
    {
        std::fesetround(mode);LocalBoundingBox box;box.m_min=low;box.m_max=high;
        // 083B4BC0..083B4C21: unsigned switch order uses bit 2 for X,
        // bit 1 for Y and bit 0 for Z; each maximum comparison stays live.
        long double maximum=0;
        for(unsigned i=0;i<8;++i){const float x=(i&4)?high.x:low.x,y=(i&2)?high.y:low.y,z=(i&1)?high.z:low.z;
            const long double square=add(add(multiply(x,x),multiply(y,y)),multiply(z,z));
            if(square>maximum)maximum=square;}
        const float origin=floatStore(referenceRoot(maximum));
        // 083B4C6C..083B4C9E: centre X remains on the x87 stack after
        // its float store. The second corner loop reloads only centre Y/Z.
        const long double centreX=multiply(add(low.x,high.x),.5f);
        const Vec3 centre{floatStore(centreX),floatStore(multiply(add(low.y,high.y),.5f)),floatStore(multiply(.5f,add(low.z,high.z)))};
        maximum=0;
        for(unsigned i=0;i<8;++i){
            volatile long double x=(long double)((i&4)?high.x:low.x)-centreX;
            volatile long double y=(long double)((i&2)?high.y:low.y)-centre.y;
            volatile long double z=(long double)((i&1)?high.z:low.z)-centre.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            const long double square=add(multiply(z,z),add(multiply(y,y),multiply(x,x)));
            if(square>maximum)maximum=square;
        }
        const float radius=floatStore(referenceRoot(maximum));
        volatile long double x=(long double)high.x-low.x,y=(long double)high.y-low.y,z=(long double)high.z-low.z;
        volatile float sx=(float)x,sz=(float)z,sy=(float)y;
        box.calcRadius();
        equal(box.m_radiusFromOrigin,origin,"083B4C21 box origin radius");equal(box.m_radiusFromCentre,radius,"083B4D30 box centre radius");
        equal(box.m_centre.x,centre.x,"083B4C94 box centre X");equal(box.m_centre.y,centre.y,"083B4C99 box centre Y");equal(box.m_centre.z,centre.z,"083B4C9E box centre Z");
        equal(box.m_size.x,sx,"083B4D4C box size X");equal(box.m_size.z,sz,"083B4D51 box size Z");equal(box.m_size.y,sy,"083B4D54 box size Y");
        check(!box.m_derivedDataDirty,"083B4D57 box dirty flag cleared");
    }
}
void closestLines()
{
    unsigned cases=0;
    const auto root=[](long double value){long double out;__asm__ volatile("fsqrt":"=t"(out):"0"(value));return out;};
    const auto same=[](long double a,long double b){return (std::isnan(a)&&std::isnan(b)) ||
        (a==b && (a!=0 || std::signbit(a)==std::signbit(b)));};
    const auto compare=[&](const Vec3& p0,const Vec3& p1,const Vec3& q0,const Vec3& q1){
        const auto expected=line_distance_reference::evaluate(p0,p1,q0,q1);
        float first=99,second=99;
        const long double actual=world::getClosestDistanceBetweenLines(p0,p1,q0,q1,first,second);
        const unsigned before=failures;
        ++cases;++checks;failures+=!same(actual,expected.distance);
        equal(first,expected.first,"083AAAAE segment first parameter");equal(second,expected.second,"083AAAB9 segment second parameter");
        if(failures!=before && before<30)
            std::fprintf(stderr,"083AA890 case %u mode %d root %La != %La inputs {%a,%a,%a} {%a,%a,%a} {%a,%a,%a} {%a,%a,%a}\n",
                cases,std::fegetround(),actual,expected.distance,p0.x,p0.y,p0.z,p1.x,p1.y,p1.z,q0.x,q0.y,q0.z,q1.x,q1.y,q1.z);
        const float stored=floatStore(expected.distance);
        for(float addition:{0.0f,0x1p-20f,std::numeric_limits<float>::quiet_NaN()})
        {
            float p=99,q=99,d=99;float* firstOutput=&p;float* secondOutput=&q;float* distanceOutput=&d;
            switch(cases%5)
            {
            case 1:distanceOutput=&p;break;
            case 2:distanceOutput=&q;break;
            case 3:secondOutput=&p;break;
            case 4:secondOutput=distanceOutput=&p;break;
            }
            const bool hit=world::checkSweptSphereToSweptSphereCollision(p0,p1,q0,q1,stored,addition,
                *firstOutput,*secondOutput,*distanceOutput);
            // 083AAE87 is a non-popping copy; the live sum and return are
            // compared at 083AAE91, after both callee parameter stores.
            volatile long double radiusSum=(long double)stored+addition;
            ++checks;failures+=hit!=(radiusSum>=expected.distance);
            equal(*distanceOutput,stored,"083AAE87 caller distance copy");
            if(firstOutput!=distanceOutput)equal(*firstOutput,firstOutput==secondOutput?expected.second:expected.first,"swept-sphere first/aliased parameter");
            if(secondOutput!=distanceOutput)equal(*secondOutput,expected.second,"swept-sphere second parameter");
        }
        return expected;
    };
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(float x:{-1.0f,1.0f,3.0f})for(float z:{-3.0f,-1.0f,1.0f})for(float y:{.13f,1.17f,2.0f})
        {
            const auto result=compare(Vec3{0,0,0},Vec3{2,0,0},Vec3{x,y,z},Vec3{x,y,z+2});
            // Independently validate all nine region trees. Their integer boundary
            // terms are exact; c alone has the 083AA9B5/083AA9BF float stores.
            volatile long double xx=(long double)x*x,yy=(long double)y*y,zz=(long double)z*z;
            volatile float xy=(float)(xx+yy),c=(float)(zz+xy);
            const long double xTerm=x<0?0:x>2?4.0L-4.0L*x:-xx;
            const long double zTerm=z>0?0:z<-2?4.0L+4.0L*z:-zz;
            volatile long double squared=(long double)c+xTerm;squared=squared+zTerm;
            ++checks;failures+=!same(result.distance,root(std::fabs(squared)));
            equal(result.first,x<0?0.0f:x>2?1.0f:x*.5f,"segment reference nine-region first parameter");
            equal(result.second,z>0?0.0f:z<-2?1.0f:-z*.5f,"segment reference nine-region second parameter");
        }
        const auto parallel=compare(Vec3{0,0,0},Vec3{1,0,0},Vec3{0,2,0},Vec3{1,2,0});
        ++checks;failures+=parallel.distance!=2;
        const auto degenerate=compare(Vec3{0,0,0},Vec3{0,0,0},Vec3{1,2,-1},Vec3{1,2,1});
        ++checks;failures+=degenerate.distance!=root(6) || degenerate.first!=1 || degenerate.second!=0;
        // Repeatable, bounded numeric inputs include unordered and overflowing
        // coefficients. No object, file, packet or original image is executed.
        std::uint32_t seed=0x1267;
        const float values[]={0.0f,-0.0f,.13f,-.37f,1.17f,2,-3,.00001f,1e20f,-1e20f,
            0x1p-149f,std::numeric_limits<float>::quiet_NaN(),INFINITY,-INFINITY};
        const auto next=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return values[seed%(sizeof(values)/sizeof(values[0]))];};
        for(unsigned i=0;i<512;++i)
        {
            const Vec3 p0{next(),next(),next()},p1{next(),next(),next()};
            const Vec3 q0{next(),next(),next()},q1{next(),next(),next()};
            compare(p0,p1,q0,q1);
        }
    }
}
#endif
Plane3 transformedPlaneOracle(Plane3 plane,const Mat4& matrix)
{
    // 083B8128..083B8156: three point products spill; normal outputs
    // spill at 083B81A7/083B81B3/083B81B6, affine point lanes stay live.
    const Vec3 point{floatStore(multiply(-(long double)plane.normal.x,plane.d)),
                     floatStore(multiply(-(long double)plane.normal.y,plane.d)),
                     floatStore(multiply(-(long double)plane.normal.z,plane.d))};
    const auto rotated=[&](const Vec3& value,unsigned lane){
        const long double first=add(multiply(matrix.m[4+lane],value.y),multiply(matrix.m[lane],value.x));
        return add(first,multiply(matrix.m[8+lane],value.z));
    };
    Plane3 out;out.normal={floatStore(rotated(plane.normal,0)),floatStore(rotated(plane.normal,1)),floatStore(rotated(plane.normal,2))};
    const long double x=add(rotated(point,0),matrix.m[12]),y=add(rotated(point,1),matrix.m[13]),z=add(rotated(point,2),matrix.m[14]);
    const long double first=add(multiply(y,out.normal.y),multiply(x,out.normal.x));
    out.d=floatStore(-add(first,multiply(z,out.normal.z)));return out;
}
void perspective()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const float args[][4]={{.8f,1.37f,.125f,333.333f},{0x1p-149f,.25f,.1f,10},
                          {.8f,0,.1f,10},{nan,1,.1f,10},{.8f,1,nan,10},{.8f,1,3e38f,3e38f},{0,1,-0.f,0.f}};
    unsigned subnormalArguments=0,finiteMidpoints=0;
    for(int rounding:{FE_TONEAREST})
      for(const auto& input:args)for(unsigned variant=0;variant<3;++variant)for(bool self:{false,true})
    {
        std::fesetround(rounding);Mat4 matrix=Mat4::getIdentity();
        if(variant==1){matrix.m[4]=.5f;matrix.m[8]=.25f;matrix.m[1]=.125f;matrix.m[9]=-.375f;
            matrix.m[2]=4;matrix.m[6]=-.5f;matrix.m[10]=.25f;matrix.m[12]=.13f;matrix.m[13]=-.37f;matrix.m[14]=1e-30f;}
        if(variant==2){const unsigned signaling=0x7f800123U;std::memcpy(&matrix.m[0],&signaling,4);std::memcpy(&matrix.m[3],&signaling,4);}
        // 083B0DF6..083B0E4B / 004942A7..004942FD: divide the live
        // half-FOV before either float argument store.
        volatile long double half=(long double)input[0]*.5L;
        volatile long double horizontal=half/(long double)input[1];
        const float a=floatStore(horizontal),b=floatStore(half);
        const float sa=library_policy_oracle::stored(x87ref::Op::ScalarSin,a),ca=library_policy_oracle::stored(x87ref::Op::ScalarCos,a);
        const float sb=library_policy_oracle::stored(x87ref::Op::ScalarSin,b),cb=library_policy_oracle::stored(x87ref::Op::ScalarCos,b);
        if(input[0]==0x1p-149f && a!=b)++subnormalArguments;
        Plane3 planes[6]={{{-ca,0,-sa},0},{{ca,0,-sa},0},{{0,cb,-sb},0},{{0,-cb,-sb},0},
                          {{0,0,-1},floatStore(-add(multiply(-1,input[2]),0))},{{0,0,1},floatStore(-add(input[3],0))}};
        for(unsigned i=0;i<4;++i)
        {
            Vec3& n=planes[i].normal;
            // 083B0F37..083B0F62 / 00494407..00494432 and repetitions:
            // live squared norm and live difference; only scaled lanes spill.
            const long double squared=add(multiply(n.z,n.z),add(multiply(n.y,n.y),multiply(n.x,n.x)));
            volatile long double difference=squared-1.L;
            if(!(0x1p-23L>std::fabs(difference)))
            {
                if(0x1p-23L>std::fabs(squared))n={0,0,0};
                else
                {
                    long double root;asm volatile("fsqrt":"=t"(root):"0"(squared));
                    if(std::isnan(root))root=std::sqrt(floatStore(squared));
                    volatile long double inverse=1.L/root;
                    n={floatStore(multiply(n.x,inverse)),floatStore(multiply(n.y,inverse)),floatStore(multiply(n.z,inverse))};
                }
            }
            planes[i].d=floatStore(-add(add(multiply(n.y,0),multiply(n.x,0)),multiply(n.z,0)));
        }
        for(auto& plane:planes)plane=transformedPlaneOracle(plane,matrix);
        // 083B12B7..083B134C / 004947B5..00494855: non-popping
        // float sum copy, then midpoint float store and live affine transform.
        const long double sum=add(input[2],input[3]);(void)floatStore(sum);
        const float midpoint=floatStore(multiply(sum,.5L));
        Vec3 expectedCenter;
        expectedCenter.x=floatStore(add(add(add(multiply(matrix.m[4],0),multiply(matrix.m[0],0)),multiply(matrix.m[8],midpoint)),matrix.m[12]));
        expectedCenter.y=floatStore(add(add(multiply(matrix.m[9],midpoint),add(multiply(matrix.m[5],0),multiply(matrix.m[1],0))),matrix.m[13]));
        expectedCenter.z=floatStore(add(add(multiply(midpoint,matrix.m[10]),add(multiply(0,matrix.m[6]),multiply(0,matrix.m[2]))),matrix.m[14]));
        Frustum actual;actual.m_transformation=matrix;
        actual.setPerspective(input[0],input[1],input[2],input[3],self?actual.m_transformation:matrix);
        for(unsigned i=0;i<6;++i)
        {
            const Vec3& n=planes[i].normal;
            equal(actual.m_planes[i].normal.x,n.x,"083B11EE / 004946BE transformed plane x");
            equal(actual.m_planes[i].normal.y,n.y,"083B11EE / 004946BE transformed plane y");
            equal(actual.m_planes[i].normal.z,n.z,"083B11EE / 004946BE transformed plane z");
            equal(actual.m_planes[i].d,planes[i].d,"083B11EE / 004946BE transformed plane distance");
            const unsigned mask=(bits(n.x)>>31)|((bits(n.y)>>30)&2)|((bits(n.z)>>29)&4);
            check(actual.m_planeOutcodes[i]==int(mask),"083B121C / 004946EF sign-bit outcode");
        }
        equal(actual.m_center.x,expectedCenter.x,"083B1341 / 0049484A center x");
        equal(actual.m_center.y,expectedCenter.y,"083B1349 / 00494852 center y");
        equal(actual.m_center.z,expectedCenter.z,"083B134C / 00494855 center z");
        equal(actual.m_fov,loaded(input[0]),"083B0DF0 / 004942A1 FOV store");
        equal(actual.m_aspect,loaded(input[1]),"083B0E03 / 004942B4 aspect store");
        equal(actual.m_nearDist,loaded(input[2]),"083B0E12 / 004942C6 near store");
        equal(actual.m_farDist,loaded(input[3]),"083B0E21 / 004942D5 far store");
        check(actual.m_type==0,"083B0E1B / 004942CF perspective type");
        for(unsigned lane=0;lane<16;++lane)
            check(bits(actual.m_transformation.m[lane])==bits(lane%4==0?loaded(matrix.m[lane]):matrix.m[lane]),
                  "083B1234 / 0049470D matrix FLD lanes and raw copies");
        if(input[2]==3e38f && variant==0 && std::isfinite(actual.m_center.z))++finiteMidpoints;
    }
    check(subnormalArguments!=0,"083B0E0E first argument retains unrounded half-FOV");
    check(finiteMidpoints!=0,"083B12C0 halves the live sum after its scratch overflow");
}
void boxRays()
{
    // bf2 083B32A0..083B3CD0 / AI 00496AC0..0049754D: six plane
    // pairs, positive distance float spill, negative distance live selection.
    // Exact axial inputs make each intersection/selection directly transcribable.
    for(int rounding:{FE_TONEAREST})
      for(bool translated:{false,true})for(unsigned axis=0;axis<3;++axis)for(float side:{-1.f,1.f})
    {
        std::fesetround(rounding);LocalBoundingBox box;box.m_min={-1,-1,-1};box.m_max={1,1,1};
        Mat4 transform=Mat4::getIdentity();
        if(translated){transform.m[12]=8;transform.m[13]=-4;transform.m[14]=2;}
        const Vec3 center{transform.m[12],transform.m[13],transform.m[14]};
        Ray3 ray;ray.origin=center;ray.direction={0,0,0};
        (&ray.origin.x)[axis]+=2*side;(&ray.direction.x)[axis]=-side;
        Vec3 point{91,92,93},normal{94,95,96};
        check(box.intersectRay(ray,transform,point,&normal),"083B3774 / 00496FCD axial entering ray");
        for(unsigned lane=0;lane<3;++lane)
        {
            const float expected=(&center.x)[lane]+(lane==axis?side:0);
            check((&point.x)[lane]==expected,"083B3728 / 00496F7E entering point copy");
            check((&normal.x)[lane]==(lane==axis?side:0),"083B3756 / 00496FAC entering plane normal");
        }
        point={91,92,93};normal={94,95,96};ray.origin=center;
        check(!box.intersectRay(ray,transform,point,&normal) && point.x==91 && normal.x==94,
              "083B3715 / 00496F6B interior ray has no entering point");
        (&ray.origin.x)[axis]+=2*side;(&ray.direction.x)[axis]=side;
        check(!box.intersectRay(ray,transform,point,&normal),"083B39C6 / 0049723E both hits behind");
        ray.origin=center;(&ray.origin.x)[axis]+=side;
        ray.direction={0,0,0};(&ray.direction.x)[(axis+1)%3]=1;
        check(!box.intersectRay(ray,transform,point,&normal),"083B3CAF / 0049752A parallel boundary refuses");
        ray.origin=center;(&ray.origin.x)[axis]+=2*side;ray.direction={0,0,0};(&ray.direction.x)[axis]=-side;
        check(box.intersectRay(ray,transform,ray.origin,&ray.direction),"083B3734 / 00496F8A aliased ray outputs");
        check((&ray.origin.x)[axis]==(&center.x)[axis]+side && (&ray.direction.x)[axis]==side,
              "083B376C / 00496FC5 normal copied after position");
    }
    LocalBoundingBox box;box.m_min={-1,-1,-1};box.m_max={1,1,1};
    Ray3 ray;ray.origin={std::numeric_limits<float>::quiet_NaN(),0,0};ray.direction={1,0,0};Vec3 point{91,92,93};
    check(!box.intersectRay(ray,Mat4::getIdentity(),point,nullptr) && point.x==91,
          "083B3715 / 00496F6B unordered distances never publish an entering point");
}
#if !defined(BF2_IMAGE_AIDLL)
void basisOracle(Vec3& x,Vec3& y,Vec3& z,bool normalized)
{
    const auto product=[](long double a,long double b){volatile long double out=a*b;return out;};
    const auto sum=[](long double a,long double b){volatile long double out=a+b;return out;};
    const auto root=[](long double value){long double out;asm volatile("fsqrt":"=t"(out):"0"(value));return std::isnan(out)?(long double)std::sqrt((float)value):out;};
    const auto store=[](long double value){volatile float out=value;return out;};
    // 083AAFAC..083AAFF3: both near-unit and magnitude tests are live.
    if(!normalized)
    {
        volatile long double squared=sum(sum(product(z.x,z.x),product(z.y,z.y)),product(z.z,z.z));
        if(!(0x1p-23L>std::fabs(squared-1.L)))
        {
            if(0x1p-23L>std::fabs(squared))z={0,0,0};
            else
            {
                volatile long double inverse=1.L/root(squared);
                z.x=store(product(z.x,inverse));z.y=store(product(z.y,inverse));z.z=store(product(z.z,inverse));
            }
        }
    }
    // 083AB024 / 083AB0C0: unordered selects the YZ denominator.
    if(!(std::fabs((long double)z.x)>=std::fabs((long double)z.y)))
    {
        volatile long double inverse=1.L/root(sum(product(z.y,z.y),product(z.z,z.z)));
        x.x=0;x.y=store(product(z.z,inverse));x.z=store(product(-(long double)z.y,inverse));
    }
    else
    {
        volatile long double inverse=1.L/root(sum(product(z.x,z.x),product(z.z,z.z)));
        volatile long double negativeZ=-(long double)z.z;
        x.y=0;x.x=store(product(negativeZ,inverse));x.z=store(product(z.x,inverse));
    }
    // 083AB065..083AB098: each output store precedes the next lane's reloads.
    volatile long double first=product(z.y,x.z),second=product(z.z,x.y);
    y.x=store(first-second);
    first=product(z.z,x.x);second=product(z.x,x.z);y.y=store(first-second);
    first=product(z.x,x.y);second=product(z.y,x.x);y.z=store(first-second);
}
void basis()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 inputs[]={{1,0,0},{0,1,0},{0,0,1},{1,2,3},{.99999994f,0,0},{0,0,0},{nan,1,2},{3e38f,2e38f,1e38f}};
    const unsigned aliases[][3]={{0,1,2},{0,1,0},{0,1,1},{0,0,2},{0,0,0}};
    for(int rounding:{FE_TONEAREST})
      for(bool normalized:{false,true})for(const Vec3& input:inputs)for(const auto& alias:aliases)
    {
        std::fesetround(rounding);Vec3 actual[3]={{2,3,4},{5,6,7},{8,9,10}};
        actual[alias[2]]=input;Vec3 expected[3];std::memcpy(expected,actual,sizeof actual);
        basisOracle(expected[alias[0]],expected[alias[1]],expected[alias[2]],normalized);
        world::generateOrthonormalBasis(actual[alias[0]],actual[alias[1]],actual[alias[2]],normalized);
        for(unsigned vector=0;vector<3;++vector)for(unsigned lane=0;lane<3;++lane)
            equal((&actual[vector].x)[lane],(&expected[vector].x)[lane],"083AAF90 basis listing/alias stores");
    }
}
void capsuleEdges()
{
    unsigned cases=0;
    const auto compare=[&](const Vec3& start,const Vec3& axis,const Vec3& edgeStart,const Vec3& edgeAxis,float radius) {
        const auto expected=line_distance_reference::capsule(start,axis,edgeStart,edgeAxis,radius,basisOracle);
        float times[2]={91,92};
        const int count=world::getIntersectionOfCapsAndEdgeInternal(start,axis,edgeStart,edgeAxis,radius,times);
        const unsigned before=failures;++cases;
        check(count==expected.count,"083AB170 capsule-edge result count");
        equal(times[0],expected.times[0],"083AB170 capsule-edge first/untouched time");
        equal(times[1],expected.times[1],"083AB170 capsule-edge second/untouched time");
        if(failures!=before && before<30)
            std::fprintf(stderr,"capsule case %u mode %d count %d/%d start {%a,%a,%a} axis {%a,%a,%a} edge {%a,%a,%a} radius %a\n",
                cases,std::fegetround(),count,expected.count,start.x,start.y,start.z,axis.x,axis.y,axis.z,edgeAxis.x,edgeAxis.y,edgeAxis.z,radius);
        // 083AB9DE..083ABA2D store both endpoints. The segment return is
        // compared live; unordered continues into the internal solver.
        const Vec3 end{floatStore(add(start.x,axis.x)),floatStore(add(start.y,axis.y)),floatStore(add(start.z,axis.z))};
        const Vec3 edgeEnd{floatStore(add(edgeStart.x,edgeAxis.x)),floatStore(add(edgeStart.y,edgeAxis.y)),floatStore(add(edgeStart.z,edgeAxis.z))};
        const auto distance=line_distance_reference::evaluate(start,end,edgeStart,edgeEnd);
        float outputTimes[2]={91,92},expectedTimes[2]={91,92};
        Vec3 points[2]={{11,12,13},{21,22,23}},expectedPoints[2]={{11,12,13},{21,22,23}};
        int expectedCount=0;
        if(!(distance.distance>radius))for(int i=0;i<expected.count;++i)
        {
            const float time=expected.times[i];
            if(time>=0 && time<=1)
            {
                expectedPoints[expectedCount]={floatStore(add(multiply(axis.x,time),start.x)),
                    floatStore(add(multiply(axis.y,time),start.y)),floatStore(add(multiply(time,axis.z),start.z))};
                expectedTimes[expectedCount++]=time;
            }
        }
        const int outputCount=world::getIntersectionOfCapsAndEdgeNew(start,axis,edgeStart,edgeAxis,radius,outputTimes,points);
        check(outputCount==expectedCount,"083AB9C0 capsule wrapper result count");
        for(unsigned i=0;i<2;++i)
        {
            equal(outputTimes[i],expectedTimes[i],"083ABB23 capsule wrapper time store");
            for(unsigned lane=0;lane<3;++lane)equal((&points[i].x)[lane],(&expectedPoints[i].x)[lane],"083ABB0C capsule wrapper live point store");
        }
        return expected;
    };
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        const Vec3 origin{0,0,0},edge{0,0,2};
        const auto parallel=compare({0,0,-1},{0,0,1},origin,edge,1);
        check(parallel.count==2 && parallel.times[0]==0 && parallel.times[1]==4,"capsule oracle positive parallel analytic case");
        const auto negative=compare({0,0,-1},{0,0,-1},origin,edge,1);
        check(negative.count==2 && negative.times[0]==0 && negative.times[1]==-4,"capsule oracle negative parallel analytic case");
        const auto cylinder=compare({-2,0,1},{1,0,0},origin,edge,1);
        check(cylinder.count==2 && cylinder.times[0]==1 && cylinder.times[1]==3,"capsule oracle cylinder analytic case");
        for(float x:{-3.f,-1.f,0.f,.13f,1.f,3.f})for(float y:{0.f,.37f,1.f,2.f})for(float z:{-2.f,0.f,.37f,2.f,4.f})
          for(const Vec3& axis:{Vec3{1,0,0},Vec3{0,0,1},Vec3{0,0,-1},Vec3{.13f,-.37f,1.17f}})
            compare({x,y,z},axis,origin,edge,1);
        std::uint32_t seed=0x6243;
        const float values[]={0.f,-0.f,.13f,-.37f,1.17f,2,-3,0x1p-23f,0x1p-149f,1e20f,-1e20f,
            std::numeric_limits<float>::quiet_NaN(),INFINITY,-INFINITY};
        const auto next=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return values[seed%(sizeof(values)/sizeof(values[0]))];};
        for(unsigned i=0;i<512;++i)
        {
            const Vec3 start{next(),next(),next()},axis{next(),next(),next()},edgeStart{next(),next(),next()},edgeAxis{next(),next(),next()};
            compare(start,axis,edgeStart,edgeAxis,next());
        }
    }
}
void orthonormalBasis()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 vectors[]={{1,0,0},{0,1,0},{0,0,1},{.13f,-.37f,1.17f},{0,0,0},{0x1p-12f,0,0},
        {.99999994f,0,0},{nan,1,2},{1e30f,-1e30f,1e30f}};
    const unsigned aliases[][3]={{0,1,2},{0,0,2},{0,1,1},{0,1,0},{0,0,0}};
    for(int rounding:{FE_TONEAREST})
      for(const Vec3& forward:vectors)for(const Vec3& up:vectors)for(const auto& alias:aliases)
    {
        std::fesetround(rounding);
        Vec3 actual[3]={{2,3,4},{5,6,7},{8,9,10}};
        actual[alias[1]]=forward;actual[alias[2]]=up;
        const auto expected=line_distance_reference::orthonormalBasis(actual,alias[0],alias[1],alias[2]);
        const int result=actual[alias[0]].makeOrthonormalBasis(actual[alias[1]],actual[alias[2]]);
        check(result==expected.code,"083B9840 basis return code");
        for(unsigned i=0;i<3;++i)for(unsigned lane=0;lane<3;++lane)
            equal((&actual[i].x)[lane],(&expected.vectors[i].x)[lane],"083B9840 basis original instruction/alias store");
    }
}
long double referenceRoot(long double value)
{long double result;__asm__ volatile("fsqrt":"=t"(result):"0"(value));return result;}
bool edgeFaceOracle(const Vec3& p0,const Vec3& p1,const Vec3& p2)
{
    // 083A0F1F..083A1285: first edge uses Z+(Y+X), second (Y+X)+Z.
    volatile long double x=(long double)p1.x-p0.x,y=(long double)p1.y-p0.y,z=(long double)p1.z-p0.z;
    volatile float ax=(float)x,ay=(float)y,az=(float)z;
    volatile long double xx=x*x,yy=y*y,zz=z*z,sum=yy+xx;sum=zz+sum;
    long double first=referenceRoot(sum);if(std::isnan(first)){volatile float arg=(float)sum;first=std::sqrt(arg);}
    x=(long double)p2.x-p0.x;y=(long double)p2.y-p0.y;z=(long double)p2.z-p0.z;
    volatile float bx=(float)x,by=(float)y,bz=(float)z;
    xx=x*x;yy=y*y;zz=z*z;sum=yy+xx;sum=sum+zz;
    long double second=referenceRoot(sum);
    if(std::isnan(second)){volatile float copy=(float)first,arg=(float)sum;first=copy;second=std::sqrt(arg);}
    float normalY=1;
    if(!(0x1.a36e2ep-14L>=first) && !(0x1.a36e2ep-14L>=second))
    {
        volatile long double a=(long double)ay*bz,b=(long double)az*by,nx=a-b;
        a=(long double)az*bx;b=(long double)bz*ax;volatile long double ny=a-b;
        a=(long double)by*ax;b=(long double)bx*ay;volatile long double nz=a-b;
        volatile float sx=(float)nx,sy=(float)ny,sz=(float)nz;
        xx=nx*nx;yy=ny*ny;zz=nz*nz;sum=yy+xx;sum=zz+sum;
        volatile float difference=(float)(sum-1.L);normalY=sy;
        if(!(0x1p-23L>std::fabs((long double)difference)))
        {
            if(0x1p-23L>std::fabs(sum))normalY=0;
            else{
                long double length=referenceRoot(sum);if(std::isnan(length)){volatile float arg=(float)sum;length=std::sqrt(arg);}
                volatile long double inverse=1.L/length;
                volatile float ignoredX=(float)((long double)sx*inverse),ignoredZ=(float)(inverse*(long double)sz);
                (void)ignoredX;(void)ignoredZ;normalY=(float)((long double)sy*inverse);
            }
        }
    }
    // The original constructor writes 0x3F5DB22D.
    return (long double)0x1.bb645ap-1f>=std::fabs((long double)normalY);
}
void collisionEdges()
{
    using namespace dice::hfe::world;
    CollisionMeshTemplate mesh;mesh.m_lods.resize(3);
    for(auto& geom:mesh.m_lods)for(int& remap:geom.colRemap)remap=-1;
    auto* lod=new CollisionMeshTemplate::Lod;
    mesh.m_lods[1].lods.push_back(lod);mesh.m_lods[1].colRemap[1]=0;
    mesh.m_lods[2].lods.push_back(nullptr);mesh.m_lods[2].colRemap[1]=0;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{1,0,0},{0,1,0},{0,0,1},{.13f,-.37f,1.17f},{nan,1,2},{INFINITY,0,0},{1e30f,-1e30f,1e30f}};
    const auto evaluate=[&](const Vec3& a,const Vec3& b,const Vec3& c,unsigned ia,unsigned ib,unsigned ic){
        lod->vertices.resize(std::max(ia,std::max(ib,ic))+1);lod->vertices[ia]=a;lod->vertices[ib]=b;lod->vertices[ic]=c;
        lod->faces={{static_cast<short>(ia),static_cast<short>(ib),static_cast<short>(ic),0}};
        lod->edgeIndices={123};const bool accepted=edgeFaceOracle(a,b,c);
        std::vector<unsigned short> expected{123};if(accepted){const unsigned short indices[]={static_cast<unsigned short>(ia),static_cast<unsigned short>(ib),static_cast<unsigned short>(ib),static_cast<unsigned short>(ic),static_cast<unsigned short>(ic),static_cast<unsigned short>(ia)};expected.insert(expected.end(),indices,indices+6);}
        mesh.buildEdgeInfo();check(lod->edgeIndices==expected,"083A0D40..083A12B6 actual mesh edge order/classification/appending");
        mesh.buildEdgeInfo();if(accepted){expected.resize(13);for(unsigned i=0;i<6;++i)expected[7+i]=expected[1+i];}
        check(lod->edgeIndices==expected,"083A1093..083A1151 repeated edge build appends all six indices");
    };
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(const auto& a:values)for(const auto& b:values)for(const auto& c:values)evaluate(a,b,c,0,1,2);
        for(unsigned centre:{bits(.866f),bits(0x1.bb5a5cp-1f)})
            for(int step=-512;step<=512;++step){const unsigned raw=centre+step;float z;std::memcpy(&z,&raw,4);evaluate(Vec3{0,0,0},Vec3{1,0,0},Vec3{0,.5f,z},0,1,2);}
        evaluate(Vec3{0,0,0},Vec3{1,0,0},Vec3{0,0,1},32768,65534,65535);
    }
}
void commanderDrop()
{
    const auto library=[](x87ref::Op operation,double argument){
        std::uint64_t raw;std::memcpy(&raw,&argument,8);
        const auto bytes=x87ref::candidate(operation,{x87ref::fromIEEE(raw,64),{}}).value.bytes();
        long double result=0;std::memcpy(&result,bytes.data(),10);return result;
    };
    const unsigned seeds[]={0,1,2,17,31,127,255,1023,12345,0x7fffffff,0x80000000,0xffffffff};
    const int bounds[][2]={{10,3},{3,4},{-2,-7},{-3,4},{2147483642,2147483647},{2147483647,-2147483647},{1073741824,0}};
    dice::hfe::world::CommanderToolState state;
    for(int rounding:{FE_TONEAREST})for(unsigned seed:seeds)for(const auto& bound:bounds)
    {
        std::fesetround(rounding);bf2crt::srand(seed);
        const int first=bf2crt::rand(),second=bf2crt::rand(),next=bf2crt::rand();
        // 080C7947/794C: 32-bit wrapping subtraction/addition, signed remainder.
        const std::uint32_t difference=std::uint32_t(bound[0])-std::uint32_t(bound[1]);int divisor;
        std::memcpy(&divisor,&difference,4);
        const std::uint32_t sum=std::uint32_t(bound[1])+std::uint32_t(first%divisor);int distance;
        std::memcpy(&distance,&sum,4);
        volatile long double angle=(long double)(second%360)/360.L;
        angle=angle*(long double)0x1.91eb851eb851fp+2;volatile double angleCopy=(double)angle,distanceCopy=(double)distance;
        const long double cosine=library(x87ref::Op::ScalarCos,angleCopy),sine=library(x87ref::Op::ScalarSin,angleCopy);
        volatile double firstCosine=(double)cosine,product=(double)((long double)distanceCopy*firstCosine);
        volatile long double sineProduct=sine*(long double)distanceCopy;
        volatile double x=(double)((long double)product-sineProduct),secondSine=(double)sineProduct;
        volatile long double z=cosine*(long double)distanceCopy;z=z+(long double)secondSine;
        bf2crt::srand(seed);const auto actual=state.CalculateRandomDropVehicleDeviation(bound[0],bound[1]);
        equal(actual.x,(float)x,"080C79A5..080C79F6 commander double result stores");
        equal(actual.y,0,"080C79F1 commander Y store");equal(actual.z,(float)z,"080C79CB..080C79F8 commander live cosine product");
        check(bf2crt::rand()==next,"080C7942 / 080C794F commander consumes two CRT draws");
    }
}
#endif
long double atan2Value(float y,float x)
{
    const auto value=x87ref::candidate(x87ref::Op::Atan2f,
        {x87ref::f32(bits(x)),x87ref::f32(bits(y))}).value.bytes();
    long double result=0; std::memcpy(&result,value.data(),10); return result;
}
// bf2 083B6980..083B6C26 / libaidll 0049A380..0049A646. The
// stores are deliberately sequenced because each output can alias any matrix lane.
void rotationOracle(const Mat4& matrix,float& z,float& x,float& y)
{
    const auto hasDirection=[](float a,float b) {
        return !(std::fabs(a)<0x1p-23f) || !(std::fabs(b)<0x1p-23f);
    };
    const auto angle=[](float a,float b,bool negative) {
        volatile long double result=atan2Value(a,b);
        if(negative)result=-result;
        result=result*(long double)57.2957763671875f;
        volatile float stored=(float)result; return stored;
    };
    if(!(1.0f>matrix.m[9]))
    {
        z=hasDirection(matrix.m[2],matrix.m[0])?angle(matrix.m[2],matrix.m[0],false):0;
        x=90; y=0;
    }
    else if(!(matrix.m[9]>-1.0f))
    {
        z=hasDirection(matrix.m[2],matrix.m[0])?angle(matrix.m[2],matrix.m[0],true):0;
        x=-90; y=0;
    }
    else
    {
        z=hasDirection(matrix.m[1],matrix.m[5])?angle(-matrix.m[1],matrix.m[5],false):0;
        volatile float argument=matrix.m[9];
        if(-1.0f>argument)argument=-1;
        else if(argument>1.0f)argument=1;
        volatile long double value=library_policy_oracle::extended(x87ref::Op::Asinf,argument);
        value=value*(long double)57.2957763671875f;
        x=(float)value;
        y=hasDirection(matrix.m[8],matrix.m[10])?angle(-matrix.m[8],matrix.m[10],false):0;
    }
}
void rotation()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    for(int rounding : {FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(float sine : {-1.1f,-1.0f,-.99999994f,-.13f,0.0f,.371f,.99999994f,1.0f,1.1f,nan})
            for(float lane : {0.0f,0x1p-24f,.1234567f,nan})
            {
                Mat4 matrix=Mat4::getIdentity();
                matrix.m[0]=lane; matrix.m[2]=lane;
                matrix.m[1]=lane; matrix.m[5]=lane;
                matrix.m[8]=lane; matrix.m[10]=lane; matrix.m[9]=sine;
                float z,x,y,ez,ex,ey;
                rotationOracle(matrix,ez,ex,ey);
                getRotationZXY(matrix,z,x,y);
                equal(z,ez,"083B6AE8 / 083B6B81 / 083B6C10 rotation z");
                equal(x,ex,"083B6A35 rotation x");
                equal(y,ey,"083B6AA9 rotation y");
                // Z can replace the subsequent asin input; X can replace a Y input.
                Mat4 expected=matrix, actual=matrix;
                rotationOracle(expected,expected.m[9],expected.m[8],expected.m[10]);
                getRotationZXY(actual,actual.m[9],actual.m[8],actual.m[10]);
                equal(actual.m[9],expected.m[9],"083B6A00 aliased z");
                equal(actual.m[8],expected.m[8],"083B6A35 aliased x");
                equal(actual.m[10],expected.m[10],"083B6AA9 aliased y");
            }
    }
}
#if !defined(BF2_IMAGE_AIDLL)
long double matrixRoot(long double argument)
{
    long double result;
    __asm__ volatile("fsqrt":"=t"(result):"0"(argument));
    if(std::isnan(result)){volatile float stored=(float)argument;result=std::sqrt(stored);}
    return result;
}
Quat matrixQuaternionOracle(const Mat4& m)
{
    // 083B89B7..083B8A23 / 083B8AC0..083B8BAF, then 083B8A29..083B8A9E.
    volatile long double trace=(long double)m.m[0]+m.m[5];trace=trace+m.m[10];
    float q[4]={};
    if(trace>0.0L)
    {
        volatile long double root=matrixRoot(trace+1.0L), scale=.5L/root;
        q[3]=(float)(.5L*root);
        volatile long double delta=(long double)m.m[9]-m.m[6];q[0]=(float)(delta*scale);
        delta=(long double)m.m[2]-m.m[8];q[1]=(float)(delta*scale);
        delta=(long double)m.m[4]-m.m[1];q[2]=(float)(delta*scale);
    }
    else
    {
        int i=m.m[5]>m.m[0]?1:0;
        if(m.m[10]>m.m[5*i])i=2;
        const int next[]={1,2,0};const int j=next[i],k=next[j];
        volatile long double argument=(long double)m.m[5*k]+m.m[5*j];
        argument=(long double)m.m[5*i]-argument;argument=argument+1.0L;
        volatile long double scale=matrixRoot(argument);
        q[i]=(float)(scale*.5L);
        if(std::fabs(scale)>0x1p-22L)scale=.5L/scale;
        volatile long double delta=(long double)m.m[4*k+j]-m.m[4*j+k];q[3]=(float)(delta*scale);
        delta=(long double)m.m[4*i+j]+m.m[4*j+i];q[j]=(float)(delta*scale);
        delta=(long double)m.m[4*i+k]+m.m[4*k+i];q[k]=(float)(delta*scale);
    }
    volatile long double ww=(long double)q[3]*q[3],xx=(long double)q[0]*q[0];
    volatile long double yy=(long double)q[1]*q[1],zz=(long double)q[2]*q[2];
    volatile long double squared=ww+xx;squared=squared+yy;squared=squared+zz;
    volatile long double length=matrixRoot(squared);
    if(!(0x1p-23L>length))
    { q[3]=(float)((long double)q[3]/length);q[0]=(float)((long double)q[0]/length);
      q[1]=(float)((long double)q[1]/length);q[2]=(float)((long double)q[2]/length); }
    else {q[3]=1;q[0]=q[1]=q[2]=0;}
    return {q[0],q[1],q[2],q[3]};
}
void matrixQuaternion()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    for(int rounding : {FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(float x : {-1.13f,0.0f,.1234567f,1.0f,nan})
            for(float y : {-1.7f,0.0f,1.0f}) for(float z : {-1.31f,0.0f,1.0f})
            {
                Mat4 matrix=Mat4::getIdentity();matrix.m[0]=x;matrix.m[5]=y;matrix.m[10]=z;
                matrix.m[1]=.371f;matrix.m[4]=-.131f;matrix.m[6]=.1234567f;
                matrix.m[9]=-.7f;matrix.m[2]=.0314159f;matrix.m[8]=-.19f;
                const Quat expected=matrixQuaternionOracle(matrix);Quat actual;actual.fromMat(matrix);
                equal(actual.w,expected.w,"083B8A88 normalized quaternion w");
                equal(actual.x,expected.x,"083B8A8F normalized quaternion x");
                equal(actual.y,expected.y,"083B8A96 normalized quaternion y");
                equal(actual.z,expected.z,"083B8A9E normalized quaternion z");
            }
    }
}
// bf2 083B85E0..083B8869. Every volatile destination is an x87
// intermediate; binary32 conversions occur only at the listing's actual stores.
void slerpOracle(Quat& out,const Quat& a,const Quat& b,float t)
{
    volatile long double byay=(long double)b.y*a.y, bxax=(long double)b.x*a.x;
    volatile long double bzaz=(long double)b.z*a.z, bwaw=(long double)b.w*a.w;
    volatile long double dot=byay+bxax; dot=dot+bzaz; dot=dot+bwaw;
    const bool negative=dot<0.0L;
    volatile long double difference=negative?dot+1.0L:1.0L-dot;
    volatile long double scale0,scale1;
    if(!(difference>(long double)0.000001))
    { scale0=1.0L-(long double)t; scale1=(long double)t; }
    else
    {
        volatile long double cosine=negative?-dot:dot;
        if(-1.0L>cosine)cosine=-1;
        else if(cosine>1.0L)cosine=1;
        volatile float argument=(float)cosine;
        const float theta=library_policy_oracle::stored(x87ref::Op::Acosf,argument);
        const float denominator=library_policy_oracle::stored(x87ref::Op::ScalarSin,theta);
        volatile long double left=1.0L-(long double)t;
        argument=(float)(left*(long double)theta);
        volatile long double sine=library_policy_oracle::extended(x87ref::Op::ScalarSin,argument);
        volatile float first=(float)(sine/(long double)denominator);
        scale0=(long double)first;
        argument=(float)((long double)t*(long double)theta);
        sine=library_policy_oracle::extended(x87ref::Op::ScalarSin,argument);
        scale1=sine/(long double)denominator;
    }
    volatile long double first=(long double)a.w*scale0, second=(long double)b.w*scale1;
    out.w=(float)(negative?first-second:first+second);
    // 083B86C1 FCHS changes the scale, before XYZ multiply/add. The FSTS
    // product copies at 083B86E5..083B86EF / 083B8803..083B880D are not reloaded.
    if(negative)scale1=-scale1;
    volatile long double ax=(long double)a.x*scale0, ay=(long double)a.y*scale0;
    volatile long double az=(long double)a.z*scale0;
    volatile long double bx=(long double)b.x*scale1, by=(long double)b.y*scale1;
    volatile long double bz=(long double)b.z*scale1;
    volatile long double x=ax+bx, y=ay+by, z=az+bz;
    out.x=(float)x; out.y=(float)y; out.z=(float)z;
}
void slerp()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Quat a{.1234567f,-.31f,.17f,.7f};
    for(int rounding : {FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(Quat b : {Quat{.3f,.71f,-.43f,.27f},Quat{-.3f,-.71f,.43f,-.27f},
                      Quat{0,0,0,2},Quat{0,0,0,-2},Quat{nan,0,0,1}})
            for(float t : {0.0f,.1234567f,.5f,.99999994f,1.0f,1.13f})
                for(int alias : {0,1,2})
                {
                    Quat expectedA=a,expectedB=b,actualA=a,actualB=b,expected{},actual{};
                    Quat& reference=alias==1?expectedA:alias==2?expectedB:expected;
                    Quat& result=alias==1?actualA:alias==2?actualB:actual;
                    slerpOracle(reference,expectedA,expectedB,t);
                    result.slerp(actualA,actualB,t);
                    equal(result.w,reference.w,"083B86C9 / 083B87EC slerp w");
                    equal(result.x,reference.x,"083B872C slerp x");
                    equal(result.y,reference.y,"083B872E slerp y");
                    equal(result.z,reference.z,"083B8731 slerp z");
                }
    }
}
#endif
}
int main()
{
    unsigned failed=0;
    for(auto block : {rotation,boxRays,perspective
#if !defined(BF2_IMAGE_AIDLL)
        ,slerp,matrixQuaternion,basis,closestLines,capsuleEdges,orthonormalBasis,commanderDrop,collisionEdges,lookAtMatrix,boxDerivedData,skeletonIk
#endif
    })
    {
        const pid_t child=fork(); if(child<0)return 2;
        if(!child)
        {
            block(); std::printf("math library: %u checks, %u failures\n",checks,failures);
            std::fflush(stdout); _exit(failures?1:0);
        }
        int status=0;
        if(waitpid(child,&status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status))++failed;
    }
    return failed?1:0;
}
#else
int main() { return 77; }
#endif
