// [TEMP] [CHOSEN, not recovered] Memory-only codec replay and listing-width oracles.
#if !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
#include "../BF2/IO/BitStream.h"
#include "x87_reference/library_policy_oracle.h"
#include <cmath>
#include <cfenv>
#include <cstdio>
#include <cstring>
#include <cstdint>
#include <limits>
#include <initializer_list>
#include <sys/wait.h>
#include <unistd.h>

using namespace dice::hfe;
using dice::hfe::io::BitStream;
namespace {
unsigned checks=0,failures=0;
void check(bool value,const char* name)
{
    ++checks;if(!value){++failures;std::fprintf(stderr,"%s\n",name);}
}
float f32(long double value){volatile float out=value;return out;}
bool same(float a,float b)
{
    if(std::isnan(a)&&std::isnan(b))return true;
    return std::memcmp(&a,&b,sizeof a)==0;
}
long double root(long double squared)
{
    long double out;asm volatile("fsqrt":"=t"(out):"0"(squared));return out;
}
// 08431620..08431679 / 08431EFE..08431F31; independent of the production helper.
Quat normalized(Quat value,bool writer)
{
    volatile long double xx=(long double)value.x*value.x,yy=(long double)value.y*value.y;
    volatile long double zz=(long double)value.z*value.z,ww=(long double)value.w*value.w;
    volatile long double first=writer?xx+ww:ww+xx;
    volatile long double second=writer?yy+first:first+yy;
    volatile long double squared=second+zz;
    volatile long double length=root(squared);
    if(std::isnan(length))length=std::sqrt(f32(squared));
    if(!(0x1p-23L>length))
    {
        value.w=f32((long double)value.w/length);value.x=f32((long double)value.x/length);
        value.y=f32((long double)value.y/length);value.z=f32((long double)value.z/length);
    }
    else value=Quat{0,0,0,1};
    return value;
}
// 084316A5..0843171B: no binary32 remap or mask conversion before FISTPLL.
std::uint32_t encoded(float value,int width)
{
    volatile long double added=(long double)value+1;
    volatile long double unit=added*0.5L;
    if(0>unit)unit=0;else if(unit>1)unit=1;
    const std::uint32_t mask=(1U<<(unsigned(width)&31))-1U;
    volatile long double scaled=unit*(long double)mask;
    std::int64_t integer;
    // Truncation is explicit in the listing, independent of the active direction.
    const auto old=std::fegetround();std::fesetround(FE_TOWARDZERO);
    asm volatile("fldt %1; fistpll %0":"=m"(integer):"m"(scaled):"st");
    std::fesetround(old);
    return std::uint32_t(integer);
}
// 08431DC2..08431DDE: quotient float spill, live doubling and subtraction.
float decoded(std::uint32_t value,int width)
{
    const std::uint32_t mask=(1U<<(unsigned(width)&31))-1U;
    const float fraction=f32((long double)value/(long double)mask);
    volatile long double doubled=(long double)fraction+fraction;
    return f32(doubled-1);
}
void put(unsigned char* bytes,unsigned& cursor,std::uint32_t value,unsigned width)
{
    for(unsigned bit=0;bit<width;++bit,++cursor)
        if((value>>bit)&1U)bytes[cursor/8]|=static_cast<unsigned char>(1U<<(cursor%8));
}
std::uint32_t bits(float value){std::uint32_t out;std::memcpy(&out,&value,4);return out;}
const int directions[]={FE_TONEAREST};
// 08432950..0843297C: the sum never spills before FCMOVBE/FSQRT.
// Unordered selects one; the sign bit negates only a strictly positive live root.
float missingComponent(const Quat& value,unsigned sign)
{
    long double missing;
    asm volatile("flds %1; fmul %%st(0),%%st; flds %2; fmul %%st(0),%%st; faddp; "
                 "flds %3; fmul %%st(0),%%st; faddp; fld1; fucomi %%st(1),%%st; "
                 "fxch %%st(1); fcmovbe %%st(1),%%st; fsubr %%st(1),%%st; "
                 "fstp %%st(1); fsqrt; fstpt %0"
                 : "=m"(missing) : "m"(value.x),"m"(value.y),"m"(value.z)
                 : "st","st(1)","cc");
    return f32(sign && missing>0 ? -missing : missing);
}
// 08432743..084327DB and repeated Y/Z blocks: float quotient/remap,
// then an unrounded quantum compared with the stored remap's magnitude.
float decodedThree(std::uint32_t integer,int width)
{
    float value;
    if(width==32)std::memcpy(&value,&integer,4);
    else value=decoded(integer,width);
    const std::uint32_t mask=width==32?0xffffffffU:(1U<<(unsigned(width)&31))-1U;
    volatile long double quantum=2.L/(long double)mask;
    return quantum>=std::fabs((long double)value)?0.f:f32((long double)value);
}
// 08430CB5..08430D34 / 08430D66..08430DEB: unsigned FILDLL, quotient
// spill, live remap, stored magnitude for the dead zone, then the angle store.
float decodedAngle(std::uint32_t integer,int width,bool reloadRemap=false)
{
    volatile long double value;
    if(width==32) {
        float raw;std::memcpy(&raw,&integer,4);value=(long double)raw;
    } else {
        const std::uint32_t mask=(1U<<(unsigned(width)&31))-1U;
        const float fraction=f32((long double)integer/(long double)mask);
        volatile long double doubled=(long double)fraction+fraction;
        value=doubled-1;
    }
    const std::uint32_t mask=width==32?0xffffffffU:(1U<<(unsigned(width)&31))-1U;
    volatile long double quantum=2.L/(long double)mask;
    if(quantum>=std::fabs((long double)f32(value)))value=0;
    else if(reloadRemap)value=f32(value); // 08430DA7 -> 08430DE2
    return f32(value*(long double)3.1415927410125732f);
}
void normalVectorRead()
{
    unsigned spillDifferences=0;
    for(int rounding:directions)for(int width:{1,8,16,24,31,32})for(unsigned sample=0;sample<64;++sample)
    {
        std::fesetround(rounding);
        unsigned char bytes[32]={};unsigned cursor=0;
        const std::uint32_t mask=width==32?0xffffffffU:(1U<<width)-1U;
        const std::uint32_t azimuthCode=width==32?bits(float(sample)/32.f-1.f):
            (sample==0?1U:0x195ac379U*(sample+1))&mask;
        const std::uint32_t elevationCode=width==32?bits(float(sample)/64.f):
            (sample<16 ? sample+1 : 0x329afb17U*(sample+2))&mask;
        put(bytes,cursor,azimuthCode,width);put(bytes,cursor,elevationCode,width);
        const float azimuth=decodedAngle(azimuthCode,width),elevation=decodedAngle(elevationCode,width,true);
        if(!same(elevation,decodedAngle(elevationCode,width)))++spillDifferences;
        // 08430DF1/08430E10 spill each elevation sine; 08430DFF/08430E20
        // multiply the live azimuth answer before the product's first float store.
        const float sine=library_policy_oracle::stored(x87ref::Op::ScalarSin,elevation);
        const Vec3 expected={f32(library_policy_oracle::extended(x87ref::Op::ScalarCos,azimuth)*(long double)sine),
            f32(library_policy_oracle::extended(x87ref::Op::ScalarSin,azimuth)*(long double)sine),
            library_policy_oracle::stored(x87ref::Op::ScalarCos,elevation)};
        BitStream stream(bytes,sizeof bytes);stream.setBitSize(cursor);stream.setReadMode();
        const Vec3 actual=stream.readNormalVector(width);
        check(same(actual.x,expected.x)&&same(actual.y,expected.y)&&same(actual.z,expected.z),
              "08430C70 decoded angle argument and live trigonometric products");
        check(stream.getBitPosition()==cursor,"08430C70 normal reader bit count");
    }
    check(spillDifferences>0,"08430DA7 elevation spill distinguishes the azimuth path");
}
void quaternionThreeWrite()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Quat values[]={{0,0,0,1},{2,3,4,-5},{3e38f,-3e38f,1,2},
        {1.00000012f,.125f,-.3f,2},{nan,0,0,1},{2,nan,0,1},{INFINITY,1,2,3},
        {.25f,-.125f,.4f,-0.f}};
    for(int rounding:directions)for(int width:{1,8,16,24,31,32})for(const Quat& input:values)
    {
        std::fesetround(rounding);
        unsigned char actual[32]={},expected[32]={};unsigned cursor=0;
        BitStream stream(actual,sizeof actual);
        Quat value=input;
        if(std::fabs(value.x)>1 || std::fabs(value.y)>1 || std::fabs(value.z)>1)value=normalized(value,true);
        put(expected,cursor,value.w<0,1);
        for(float lane:{value.x,value.y,value.z})
            put(expected,cursor,width==32?bits(f32((long double)lane)):encoded(lane,width),width);
        stream.writeUnitQuaternion3Comp(input,width);
        check(stream.getWriteBitPosition()==cursor,"08432040 three-component writer bit count");
        check(std::memcmp(actual,expected,(cursor+7)/8)==0,"08432090 live length and 0843213B quantization packet");
    }
}
void quaternionThreeRead()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Quat raw[]={{0,0,0,0},{.3f,.4f,.25f,0},{1,0,0,0},{nan,0,0,0},
                     {INFINITY,1,2,0},{.70710677f,.70710677f,0,0},{.125f,.25f,.375f,0}};
    for(int rounding:directions)for(int width:{1,8,16,24,31,32})
      for(unsigned sample=0;sample<7;++sample)for(unsigned sign:{0u,1u})
    {
        std::fesetround(rounding);
        unsigned char bytes[32]={};unsigned cursor=0;put(bytes,cursor,sign,1);
        Quat expected;float* lanes[]={&expected.x,&expected.y,&expected.z};
        const float rawLanes[]={raw[sample].x,raw[sample].y,raw[sample].z};
        for(unsigned lane=0;lane<3;++lane)
        {
            // 08432743 FILDLL keeps the low bits: 0x40000040 / 0x7fffffff
            // rounds above .5; converting both words to float first yields .5.
            const std::uint32_t integer=width==32?bits(rawLanes[lane]):
                sample==6 && width==31 && lane==0 ? 0x40000040U :
                (0x195ac379U*(sample+lane+1))&((1U<<width)-1U);
            put(bytes,cursor,integer,width);*lanes[lane]=decodedThree(integer,width);
        }
        expected.w=missingComponent(expected,sign);
        BitStream stream(bytes,sizeof bytes);stream.setBitSize(cursor);
        stream.setReadMode();
        const Quat actual=stream.readUnitQuaternion3Comp(width);
        check(same(actual.x,expected.x)&&same(actual.y,expected.y)&&same(actual.z,expected.z)&&same(actual.w,expected.w),
              "084326F0 component decode, live sum, unordered clamp and positive-zero sign");
        check(stream.getBitPosition()==cursor,"084326F0 three-component reader bit count");
    }
}
void quaternionWrite()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const std::uint32_t signalingBits=0x7f800123U;float signaling;std::memcpy(&signaling,&signalingBits,4);
    const Quat values[]={{0,0,0,1},{0.125f,-.25f,.5f,2},{2,3,4,5},{3e38f,-3e38f,1,2},
                         {1.00000012f,0,0,.0001f},{nan,0,0,1},{2,nan,0,1},{INFINITY,1,2,3},
                         {signaling,-0.0f,0,1}};
    for(int rounding:directions)for(int width:{1,8,16,24,31,32})for(const Quat& original:values)
    {
        std::fesetround(rounding);
        unsigned char actual[32]={},expected[32]={};BitStream stream(actual,sizeof actual);
        unsigned cursor=0;put(expected,cursor,5,3);const unsigned prefix=5;stream.writeBits(&prefix,3);
        Quat value=original;
        if(std::fabs(value.x)>1 || std::fabs(value.y)>1 || std::fabs(value.z)>1)value=normalized(value,true);
        for(float lane:{value.w,value.x,value.y,value.z})
        {
            std::uint32_t raw=bits(lane);
            if((raw&0x7f800000U)==0x7f800000U && (raw&0x007fffffU))raw|=0x00400000U;
            put(expected,cursor,width==32?raw:encoded(lane,width),width);
        }
        stream.writeUnitQuaternion(original,width);
        check(stream.getWriteBitPosition()==cursor,"084315D0 writer bit count");
        check(std::memcmp(actual,expected,(cursor+7)/8)==0,"084315D0 writer listing packet");
    }
}
void quaternionRead()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Quat raw[]={{0,0,0,0},{1,2,3,4},{0x1p-24f,0,0,0},{nan,1,2,3},{INFINITY,1,2,3}};
    for(int rounding:directions)for(int width:{1,8,16,24,31,32})for(unsigned sample=0;sample<5;++sample)
    {
        std::fesetround(rounding);
        unsigned char bytes[32]={};unsigned cursor=0;Quat expected;
        float* lanes[]={&expected.w,&expected.x,&expected.y,&expected.z};
        const float rawLanes[]={raw[sample].w,raw[sample].x,raw[sample].y,raw[sample].z};
        for(unsigned lane=0;lane<4;++lane)
        {
            const std::uint32_t integer=width==32?bits(rawLanes[lane]):(0x195ac379U*(sample+lane+1))&((1U<<width)-1U);
            put(bytes,cursor,integer,width);*lanes[lane]=width==32?rawLanes[lane]:decoded(integer,width);
        }
        expected=normalized(expected,false);
        BitStream stream(bytes,sizeof bytes);stream.setBitSize(cursor);
        const Quat actual=stream.readUnitQuaternion(width);
        check(same(actual.w,expected.w)&&same(actual.x,expected.x)&&same(actual.y,expected.y)&&same(actual.z,expected.z),
              "08431D60 reader listing components");
    }
    // readBits refuses a truncated field; the codec still normalizes its zero prefill.
    unsigned char bytes[1]={};BitStream shortStream(bytes,sizeof bytes);shortStream.setBitSize(0);
    const Quat actual=shortStream.readUnitQuaternion(32);
    check(same(actual.w,1)&&same(actual.x,0)&&same(actual.y,0)&&same(actual.z,0),"08431D60 truncated raw fields become identity");
}
void vectorWrite()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{0x1p-24f,0,0},{127.99999f,.04f,0},{2047.9999f,.5f,0},
                         {-1,2,-3},{3e38f,2e38f,1e38f},{nan,1,2},{INFINITY,0,0}};
    const Vec3 references[]={{0,0,0},{-.000001f,.25f,-2},{-3e38f,2e38f,1e38f}};
    const unsigned tables[][7]={{32,20,16,12},{32,12,10,8},{28,24,20,16,12,10,8}};
    unsigned changedSelectors=0;
    for(int rounding:directions)for(unsigned kind=0;kind<3;++kind)for(bool relative:{false,true})
      for(float scale:{1.0f,.25f,-1.0f,0.0f,3e38f})for(const Vec3& original:values)for(const Vec3& reference:references)
    {
        std::fesetround(rounding);BitStream::m_relativeCompressionEnabled=relative;
        // 08432A5E..08432AB4 (08432F8E / 084334BD): inverse float,
        // live differences through norm, stored differences for the payload.
        const float inverse=f32(1.L/(long double)scale);
        volatile long double x=(long double)original.x-reference.x,y=(long double)original.y-reference.y;
        volatile long double z=(long double)original.z-reference.z;
        const float delta[]={f32(x),f32(y),f32(z)};
        volatile long double xx=x*x,yy=y*y,zz=z*z,first=yy+xx,squared=first+zz;
        volatile long double length=root(squared);
        if(std::isnan(length))length=std::sqrt(f32(squared));
        volatile long double scaled=length*(long double)inverse;
        unsigned selector=0;
        if(kind==2 && 0x1p-23L>length)selector=7;
        else if(kind==2 || relative)
            for(unsigned i=kind==2?6:3;i;--i)
                if((long double)float(1U<<(tables[kind][i]-1))>scaled){selector=i;break;}
        // Directed examples must distinguish an early length spill from the listing.
        if(kind==1 && relative && scale==1 && reference.x==0 && reference.y==0 && reference.z==0)
        {
            const float early=f32(length);
            unsigned oldSelector=0;
            for(unsigned i=3;i;--i)if(float(1U<<(tables[kind][i]-1))>early){oldSelector=i;break;}
            changedSelectors+=oldSelector!=selector;
        }
        unsigned char actual[32]={},expected[32]={};unsigned cursor=0;
        put(expected,cursor,selector,kind==2?3:2);
        if(selector==0)
            for(float lane:{original.x,original.y,original.z})put(expected,cursor,bits(lane),32);
        else if(selector!=7)
            for(float lane:delta)
            {
                const float product=f32((long double)lane*inverse);std::int32_t quantized;
                asm volatile("cvttss2si %1,%0":"=r"(quantized):"x"(product));
                const unsigned sign=quantized<0;const std::uint32_t magnitude=sign?0U-std::uint32_t(quantized):std::uint32_t(quantized);
                put(expected,cursor,sign,1);put(expected,cursor,magnitude,tables[kind][selector]-1);
            }
        BitStream stream(actual,sizeof actual);
        if(kind==0)stream.writeCompressedVector(original,reference,scale);
        else if(kind==1)stream.writeHighCompressedVector(original,reference,scale);
        else stream.writeCompressedVector2(original,reference,scale);
        check(stream.getWriteBitPosition()==cursor,"08432A50/08432F80/084334B0 vector bit count");
        check(std::memcmp(actual,expected,(cursor+7)/8)==0,"08432A50/08432F80/084334B0 vector listing packet");
    }
    check(changedSelectors!=0,"0843300E live selector comparison differs from premature float store");
}
}
int main()
{
    unsigned failed=0;
    for(auto block:{quaternionWrite,quaternionRead,vectorWrite,quaternionThreeWrite,quaternionThreeRead,normalVectorRead})
    {
        std::fflush(nullptr);const pid_t child=fork();
        if(!child){block();std::printf("bitstream arithmetic: %u checks, %u failures\n",checks,failures);std::fflush(nullptr);_exit(failures?1:0);}
        int status=0;if(child<0 || waitpid(child,&status,0)!=child || !WIFEXITED(status) || WEXITSTATUS(status))++failed;
    }
    return failed?1:0;
}
#else
int main(){return 77;}
#endif
