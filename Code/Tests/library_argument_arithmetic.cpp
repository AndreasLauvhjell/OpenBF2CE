// [TEMP] [CHOSEN, not recovered] Independent numeric transcriptions of ELF stores.
#include "../BF2/Game/Objects/Game/ArtilleryArithmetic.h"
#include "../BF2/Game/Objects/SpawnRotationArithmetic.h"
#include "../BF2/Game/GameLogic/CollisionTypeArithmetic.h"
#include "../BF2/Game/GameLogic/CollisionFrameArithmetic.h"
#include "../BF2/Game/GameLogic/CollisionProjectionArithmetic.h"
#include "../BF2/Game/GameLogic/CollisionDirectionArithmetic.h"
#include "../BF2/Game/GameLogic/CollisionImpactArithmetic.h"
#include "../BF2/Game/Objects/Base/CameraShakeArithmetic.h"
#include "../BF2/Game/Objects/Base/BundleLaunchArithmetic.h"
#include "../BF2/Game/Objects/Base/DeathCameraArithmetic.h"
#include "../BF2/Scene/Object/GroundContactArithmetic.h"
#include "../BF2/Sound/EngineSwayArithmetic.h"
#include "../BF2/Game/Objects/Visual/LightDirectionArithmetic.h"
#include "../BF2/Animation/BoneAnimation/RagDollAxisArithmetic.h"
#include "../BF2/Animation/BoneAnimation/RagDollSimulationArithmetic.h"
#include "../BF2/Game/Objects/Game/AreaDistanceArithmetic.h"
#include "../BF2/Game/Objects/Game/TraversalArithmetic.h"
#include "../BF2/Game/Objects/Game/RopePullArithmetic.h"
#include "../BF2/Game/Objects/Game/RopeCollisionArithmetic.h"
#include "../BF2/Game/Objects/Game/LadderCollisionArithmetic.h"
#include "../BF2/Game/Objects/Game/WindowEffectArithmetic.h"
#include "../BF2/Game/Objects/Game/SpawnerDisplacementArithmetic.h"
#include "../BF2/Game/Objects/Game/ZiplineCollisionArithmetic.h"
#include "../BF2/Game/Objects/Game/TriggerTargetArithmetic.h"
#include "../BF2/Game/Objects/Game/LibrarySiteArithmetic.h"
#include "../BF2/Game/Objects/Fx/EffectMotionArithmetic.h"
#include "../BF2/Game/Objects/Fx/EffectProperties.h"
#include "../BF2/Animation/BoneAnimation/AnimationSampleArithmetic.h"
#include "../BF2/Animation/BoneAnimation/IkProjectionArithmetic.h"
#include "../BF2/Game/Objects/Game/ZiplineEndpointArithmetic.h"
#include "../BF2/Game/Objects/Game/ZiplineUpdateArithmetic.h"
#include "../BF2/Game/GameLogic/ProjectileCollisionArithmetic.h"
#include "../BF2/Game/Objects/Game/RopeDismountArithmetic.h"
#include "../BF2/Physics/ZiplineMotionArithmetic.h"
#include "../BF2/Animation/BoneAnimation/CompressedAnim.h"
#include "../BF2/Math/Quat.h"
#include "../BF2/Game/Objects/Projectiles/ProjectileFrame.h"
#include "x87_reference/library_policy_oracle.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <cfenv>
#include <limits>
#include <initializer_list>
#if !defined(_MSC_VER)
#include "retail_seams/fixture_blocks.h"
#include <sys/wait.h>
#include <unistd.h>
#endif
#if DEDICATED && !defined(_MSC_VER) && (defined(__i386__) || defined(__x86_64__))
namespace {
using dice::hfe::Vec3;
using dice::hfe::Mat4;
using namespace dice::hfe::world;
unsigned checks, failures;
unsigned bits(float value) { unsigned result; std::memcpy(&result, &value, 4); return result; }
unsigned opaque(unsigned value) { volatile unsigned held=value; return held; }
void equalBits(unsigned actual, unsigned expected, const char* name)
{
    ++checks;
    if (actual != expected) {
        ++failures;
        std::fprintf(stderr, "%s got=0x%08x expected=0x%08x\n", name, actual, expected);
    }
}
void equal(float actual, float expected, const char* address)
{
    ++checks;
    if (bits(actual) != bits(expected) && !(std::isnan(actual) && std::isnan(expected)))
    {
        ++failures;
        std::fprintf(stderr, "%s actual=%a expected=%a\n", address, actual, expected);
    }
}
long double root(long double value)
{
    long double result;
    __asm__ volatile("fsqrt" : "=t"(result) : "0"(value));
    return result;
}
// The listing uses a float near-unit subtraction, a live magnitude test and
// an extended reciprocal. All stores in this oracle are explicit volatile
// destinations of the widths in 0816D5C3 / 0816DBA4 / 0816DBB2 / 0816DBB7.
Vec3 normalize(Vec3 value, long double squared)
{
    volatile float difference = (float)(squared - 1.0L);
    if (1.192092896e-07f > std::fabs(difference))
        return value;
    if (!(1.192092896e-07f > std::fabs(squared)))
    {
        volatile long double inverse = 1.0L / root(squared);
        volatile float x = (float)((long double)value.x * inverse);
        volatile float y = (float)((long double)value.y * inverse);
        volatile float z = (float)(inverse * (long double)value.z);
        return {x, y, z};
    }
    return {0, 0, 0};
}
void artillery()
{
    for (float to : {-12345.67f, -.13f, 0.0f, 1.0f})
        for (float from : {-.37f, 0.0f, 1.0e30f})
        {
            volatile long double difference = (long double)to - from;
            volatile float height = (float)std::fabs(difference);
            equal(artillery_arithmetic::heightDifference(to, from), height, "0816D620 height");
        }
    unsigned differs = 0;
    for (float v : {100.0f, 137.19f, 250.1f})
        for (float g : {9.81f, 13.17f})
            for (float distance : {21.3f, 137.7f, 250.01f})
                for (float h : {0.0f, 1.234567f, 50.1f})
                {
                    // 0816D698..0816D70B, including the FADD doubling and
                    // the FCHS before multiplying the negative half.
                    volatile long double v2 = (long double)v * v;
                    volatile long double twice = v2 + v2;
                    volatile long double denominator = (long double)g * distance;
                    volatile long double factor = twice / denominator;
                    volatile long double negative = -factor;
                    negative = 0.5L * negative;
                    volatile long double half = 0.5L * factor;
                    volatile long double square = half * half;
                    volatile long double height = (long double)h * -2.0L;
                    volatile long double numerator = v2 * height;
                    denominator = (long double)distance * distance;
                    denominator = denominator * g;
                    volatile long double inner = numerator / denominator;
                    inner = inner + 1.0L;
                    volatile long double discriminant = square - inner;
                    volatile float argument = (float)(negative + root(discriminant));
                    const float actual = artillery_arithmetic::launchArgument(v, g, distance, h);
                    equal(actual, argument, "0816D70B artillery argument");
                    const float oldV2 = v * v, oldF = 2.0f * oldV2 / (g * distance), oldHalf = .5f * oldF;
                    const float old = -oldHalf + std::sqrt(oldHalf * oldHalf -
                        (oldV2 * (-2.0f * h) / (distance * distance * g) + 1.0f));
                    differs += bits(actual) != bits(old);
                }
    ++checks; failures += !differs;
    for (const Vec3& to : {Vec3{1.01f, 2.03f, 3.07f}, Vec3{12345.67f, .123f, -.3f}, Vec3{0,0,0}})
    {
        const Vec3 from{.13f, -.17f, 1.37f};
        volatile long double x = (long double)to.x - from.x, y = (long double)to.y - from.y;
        volatile long double z = (long double)to.z - from.z;
        volatile long double xx = x*x, yy = y*y, zz = z*z;
        volatile long double squared = yy + xx; squared = squared + zz;
        const Vec3 expected = normalize({(float)x, (float)y, (float)z}, squared);
        const Vec3 actual = artillery_arithmetic::direction(from, to);
        equal(actual.x, expected.x, "0816DBA4 direction x");
        equal(actual.y, expected.y, "0816DBB2 direction y");
        equal(actual.z, expected.z, "0816DBB7 direction z");
        // 0816D74F..0816D7B6, then 0816D8D2..0816D930.
        for (float transformY : {0.0f, .1f, .7f})
        {
            volatile long double numerator = (long double)actual.y * actual.y;
            volatile long double subtract = (long double)transformY * transformY;
            numerator = numerator - subtract;
            volatile long double denominator = (long double)actual.x * actual.x;
            volatile long double z2 = (long double)actual.z * actual.z;
            denominator = denominator + z2;
            volatile long double quotient = numerator / denominator;
            quotient = quotient + 1.0L;
            volatile long double scale = root(quotient);
            const Vec3 result = artillery_arithmetic::horizontalDirection(actual, transformY);
            equal(result.x, (float)((long double)actual.x * scale), "0816D7B1 horizontal x");
            equal(result.z, (float)((long double)actual.z * scale), "0816D7B6 horizontal z");
        }
        volatile float zero = (float)(0.0L * actual.x);
        volatile float numerator = (float)((long double)zero + actual.z);
        volatile long double denominator = (long double)actual.x * actual.x;
        volatile long double z2 = (long double)actual.z * actual.z;
        denominator = denominator + z2;
        volatile long double cosine = (long double)numerator / root(denominator);
        if (-1.0L > cosine) cosine = -1.0L;
        else if (cosine > 1.0L) cosine = 1.0L;
        equal(artillery_arithmetic::yawArgument(actual), (float)cosine, "0816D930 yaw argument");
        equal(artillery_arithmetic::horizontalLength(actual.x, actual.z), (float)root(denominator),
              "0816D811 horizontal multiplicand");
    }
    for(const Vec3& input : {Vec3{1.0f,.000245f,0},Vec3{0,0,0},Vec3{.13f,-.37f,.77f}})
    {
        volatile long double xx=(long double)input.x*input.x, yy=(long double)input.y*input.y;
        volatile long double zz=(long double)input.z*input.z;
        volatile long double sum=yy+xx; sum=sum+zz;
        Vec3 actual=input; const Vec3 expected=normalize(input,sum);
        artillery_arithmetic::normalizeVertical(actual);
        equal(actual.x,expected.x,"0816D859..0816D898 vertical x");
        equal(actual.y,expected.y,"0816D859..0816D898 vertical y");
        equal(actual.z,expected.z,"0816D859..0816D898 vertical z");
    }
}
void spawn()
{
    using dice::hfe::spawn_rotation_arithmetic::direction;
    for (float p : {0.0f, .1234567f, 16777216.0f})
        for (float offset : {.125f, 1.0000001f, 3.19f})
        {
            const Vec3 position{p, 1.31f, -.7f}, off{offset, 1.11f, 2.03f}, last{p, .3f, -.1f};
            // 0811550C..08115574: additions are NOT reloaded from the
            // dead float marker copies; the first root uses wide differences.
            volatile long double x = (long double)off.x + position.x; x = x - last.x;
            volatile long double y = (long double)off.y + position.y; y = y - last.y;
            volatile long double z = (long double)off.z + position.z; z = z - last.z;
            volatile long double xx=x*x, yy=y*y, zz=z*z;
            volatile long double sum=yy+xx; sum=sum+zz;
            const bool near = 1.0L > root(sum);
            Vec3 expected{(float)x,(float)y,(float)z};
            if (!near)
            {
                // 0811557A reloads the saved component copies.
                xx=(long double)expected.x*expected.x; yy=(long double)expected.y*expected.y;
                zz=(long double)expected.z*expected.z; sum=yy+xx; sum=sum+zz;
                expected=normalize(expected,sum);
            }
            bool actualNear=false;
            const Vec3 actual=direction(position,off,last,actualNear);
            ++checks; failures += actualNear!=near;
            equal(actual.x,expected.x,"0811565D spawn x");
            equal(actual.y,expected.y,"0811566B spawn y");
            equal(actual.z,expected.z,"0811566E spawn z");
        }
}
void collision()
{
    for (float x : {-.1234567f, .3f, .7f}) for (float y : {.2f, .41f}) for(float h : {.1f, .7f, 3.0f})
    {
        const Vec3 speed{x,y,.1f}, normal{.41f,-.79f,.13f};
        volatile long double dot=(long double)normal.y*speed.y;
        volatile long double term=(long double)normal.x*speed.x; dot=dot+term;
        term=(long double)normal.z*speed.z; dot=dot+term;
        volatile long double incidence=-dot;
        volatile long double square=incidence*incidence; square=1.0L-square;
        volatile long double output=root(square); output=output*h;
        volatile long double argument=1.0L-output; argument=argument*(long double)1.5707964f;
        const auto actual=collision_type_arithmetic::arguments(speed,normal,h);
        equal(actual.output,(float)output,"080DEF9E collision output");
        equal(actual.angle,(float)argument,"080DEFB0 collision argument");
        equal(actual.incidence,(float)incidence,"080DEFAA collision incidence");
    }
}
void camera()
{
    for(float x : {.1000001f,1.31f,13.7f}) for(float maximum : {1.91f,19.13f,137.9f})
    {
        const Vec3 velocity{x,.13f,.37f};
        volatile long double xx=(long double)velocity.x*velocity.x, yy=(long double)velocity.y*velocity.y;
        volatile long double zz=(long double)velocity.z*velocity.z;
        volatile long double sum=xx+yy; sum=sum+zz;
        volatile long double speed=root(sum);
        volatile long double range=(long double)maximum-(long double).1234567f;
        volatile long double scale=speed-(long double).1234567f; scale=scale/range;
        if(0.0L>scale)scale=0.0L; else if(scale>1.0L)scale=1.0L;
        volatile float amplitude=(float)(scale*(long double).0314159f);
        equal(camera_shake_arithmetic::speedAmplitude(camera_shake_arithmetic::speed(velocity),
            .1234567f,maximum,.0314159f),amplitude,"081DC4F8 camera amplitude");
    }
    for(float phase : {.125f,.99999994f,1.0f}) for(float dt : {.01666667f,.1234567f})
    {
        volatile long double next=(long double)dt*(long double)7.1f;
        next=next+(long double)phase;
        volatile float expected=(float)next;
        if(next>1.0L)expected=(float)(next-1.0L);
        equal(camera_shake_arithmetic::advancePhase(phase,dt,7.1f),expected,"081DC41D..081DC427 phase");
    }
}
void ground()
{
    for(float y : {1.0f,16777216.0f,-.713f}) for(float radius : {.1234567f,1.91f})
        for(float margin : {.013579f,.7f})
        {
            volatile long double limit=(long double)y-radius; limit=limit+margin;
            // A live return immediately above the threshold would be lost by
            // the old float local (0831CB0C has no result store before FUCOMIP).
            const long double height=std::nextafter((long double)(float)limit,
                std::numeric_limits<long double>::infinity());
            ++checks; failures+=ground_contact_arithmetic::close(bf2x87::wide(height),y,radius,margin)!=(height>limit);
            volatile long double offset=(long double)radius-margin;
            volatile float storedOffset=(float)offset, destination=(float)((long double)y-offset);
            const auto actual=ground_contact_arithmetic::rayHeight(y,radius,margin);
            equal(actual.offset,storedOffset,"0831CB66 ground offset");
            equal(actual.end,destination,"0831CB89 ray end y");
            // 08219851 stores height; 08219867 subtracts the radius without a
            // store before 0821986C FUCOMI / 08219870 JAE. Equality is ordered.
            volatile long double edge=(long double)y-radius;
            volatile float ground=(float)edge;
            ++checks;
            failures+=ground_contact_arithmetic::explosionTouchesGround(ground,y,radius)!=(ground>=edge);
        }
    const float nan=std::numeric_limits<float>::quiet_NaN();
    ++checks; failures+=ground_contact_arithmetic::explosionTouchesGround(nan,1,1);
    ++checks; failures+=ground_contact_arithmetic::explosionTouchesGround(1,nan,1);
    ++checks; failures+=ground_contact_arithmetic::explosionTouchesGround(1,1,nan);
}
void closeVehicleShake()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 origins[]={{0,0,0},{.13f,-.37f,1.17f},{16777216.f,1,0}};
    const Vec3 positions[]={{1,1,0},{.13f,.37f,1.17f},{7,0,0},{0,0,0},{nan,1,2},{1e30f,-1e30f,1e30f}};
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(const auto& own:origins)for(const auto& other:positions)for(float range:{7.f,.13f,0.f,nan})
        {
            // 081DC65D/662/667 retain all differences despite their copies.
            volatile long double x=(long double)other.x-own.x,y=(long double)other.y-own.y,z=(long double)other.z-own.z;
            volatile long double xx=x*x,yy=y*y,zz=z*z;
            volatile long double sum=yy+xx;sum=zz+sum;
            long double distance=root(sum);
            if(std::isnan(distance)){volatile float argument=(float)sum;distance=std::sqrt(argument);}
            volatile long double strength=(long double)range-distance;strength=strength/(long double)range;
            const auto actual=camera_shake_arithmetic::closeVehicleStrength(own,other,range);
            equal(bf2x87::store(actual),(float)strength,"081DC6B3 / 081DC7E7 proximity winner store");
            volatile float threshold=(float)strength;
            ++checks;failures+=bf2x87::quietGreater(actual,bf2x87::wide(threshold))!=(strength>(long double)threshold);
            ++checks;failures+=bf2x87::quietGreater(actual,bf2x87::wide(0))!=(strength>0.L);
        }
    }
}
void traversalDirections()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 origins[]={{0,0,0},{.13f,-.37f,1.17f},{16777216.f,1,0}};
    const Vec3 ends[]={{1,0,0},{.99999994f,0,0},{.13f,.37f,1.17f},{0x1p-12f,0,0},{0,0,0},{nan,1,2},{1e30f,-1e30f,1e30f}};
    const auto oracle=[](const Vec3& a,const Vec3& b,bool savedInput,bool savedDifference) {
        volatile long double x=(long double)a.x-b.x,y=(long double)a.y-b.y,z=(long double)a.z-b.z;
        volatile float sx=(float)x,sy=(float)y,sz=(float)z;
        if(savedInput){x=sx;y=sy;z=sz;}
        volatile long double xx=x*x,yy=y*y,zz=z*z,sum=xx+yy;sum=sum+zz;
        volatile long double difference=sum-1.L;
        if(savedDifference){volatile float copy=(float)difference;difference=copy;}
        Vec3 out{sx,sy,sz};
        if(!(0x1p-23L>std::fabs(difference)))
        {
            if(0x1p-23L>std::fabs(sum))return Vec3{0,0,0};
            long double length=root(sum);if(std::isnan(length)){volatile float argument=(float)sum;length=std::sqrt(argument);}
            volatile long double inverse=1.L/length;
            out.x=(float)((long double)sx*inverse);out.y=(float)((long double)sy*inverse);out.z=(float)(inverse*(long double)sz);
        }
        return out;
    };
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(const auto& start:origins)for(const auto& end:ends)
        {
            for(bool spill:{false,true})
            {
                const auto actual=traversal_arithmetic::normalisedDifference(end,start,false,spill);
                const auto expected=oracle(end,start,false,spill);
                for(unsigned i=0;i<3;++i)equal((&actual.x)[i],(&expected.x)[i],spill?"081D1007 zipline unit-difference store":"0817A805 climbable live unit difference");
                for(float threshold:{.13f,.99999994f,nan})
                {
                    const int a=actual.y>threshold?1:actual.y<-threshold?-1:0;
                    const int b=expected.y>threshold?1:expected.y<-threshold?-1:0;
                    ++checks;failures+=a!=b;
                }
            }
            const Vec3 rounded{(float)((long double)end.x-start.x),(float)((long double)end.y-start.y),(float)((long double)end.z-start.z)};
            const auto actual=zipline_collision_arithmetic::normal(rounded),expected=oracle(end,start,true,true);
            for(unsigned i=0;i<3;++i)equal((&actual.x)[i],(&expected.x)[i],"081A52C1 RopeLink unit-difference store");
        }
    }
}
void ziplineTerrainArguments()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 positions[]={{.13f,-.37f,1.17f},{16777216.f,1,0},{0,0,0},{nan,1,2}};
    const Vec3 axes[]={{1,0,0},{.99999994f,0,0},{.13f,.37f,1.17f},{0x1p-12f,0,0},{0,0,0},{nan,1,2},{1e30f,-1e30f,1e30f}};
    for(int rounding:{FE_TONEAREST})
      for(const auto& position:positions)for(const auto& axis:axes)for(float height:{1.8f,.13f,0.f,nan,INFINITY})
    {
        std::fesetround(rounding);
        Vec3 expectedAxis=axis;
        volatile long double yy=(long double)axis.y*axis.y,xx=(long double)axis.x*axis.x,zz=(long double)axis.z*axis.z;
        volatile long double sum=yy+xx;sum=sum+zz;volatile float difference=(float)(sum-1.L);
        if(!(0x1p-23L>std::fabs((long double)difference)))
        {
            if(0x1p-23L>std::fabs(sum))expectedAxis={0,0,0};
            else {
                long double length=root(sum);if(std::isnan(length)){volatile float arg=(float)sum;length=std::sqrt(arg);}
                volatile long double inv=1.L/length;
                expectedAxis={(float)((long double)axis.x*inv),(float)((long double)axis.y*inv),(float)(inv*(long double)axis.z)};
            }
        }
        const auto normal=zipline_collision_arithmetic::normal(axis,true),down=zipline_collision_arithmetic::down(height);
        const auto end=zipline_collision_arithmetic::terrainEnd(position,down,normal);
        for(unsigned lane=0;lane<3;++lane)
        {
            volatile long double product=(long double)height*(lane==1?-1.L:0.L);volatile float savedDown=(float)product;
            volatile long double sum=(long double)savedDown+(&position.x)[lane];sum=sum-(&expectedAxis.x)[lane];
            equal((&down.x)[lane],savedDown,"081D436E/4376/437C down lane store");
            equal((&normal.x)[lane],(&expectedAxis.x)[lane],"081D43BD/4534/4542/4545 terrain direction");
            equal((&end.x)[lane],(float)sum,"081D449A/44A0/44A6 terrain endpoint live sum");
        }
    }
}
void movingTarget()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 vectors[]={{0,0,0},{.13f,-.37f,1.17f},{1,1,0},{.99999994f,0,0},{16777216.f,1,0},{nan,1,2},{1e30f,-1e30f,1e30f}};
    const auto distance=[](const Vec3& first,const Vec3& second) {
        volatile long double x=(long double)second.x-first.x,y=(long double)second.y-first.y,z=(long double)second.z-first.z;
        volatile long double xx=x*x,yy=y*y,zz=z*z,sum=yy+xx;sum=zz+sum;
        long double result=root(sum);if(std::isnan(result)){volatile float arg=(float)sum;result=std::sqrt(arg);}return result;
    };
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(const auto& current:vectors)for(const auto& finish:vectors)
        {
            volatile long double x=(long double)finish.x-current.x,y=(long double)finish.y-current.y,z=(long double)finish.z-current.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,sum=yy+xx;sum=zz+sum;
            Vec3 expected{sx,sy,sz};volatile float difference=(float)(sum-1.L);
            if(!(0x1p-23L>std::fabs((long double)difference)))
            {
                if(0x1p-23L>std::fabs(sum))expected={0,0,0};
                else {
                    long double magnitude=root(sum);if(std::isnan(magnitude)){volatile float arg=(float)sum;magnitude=std::sqrt(arg);}
                    volatile long double inverse=1.L/magnitude;
                    expected={(float)((long double)sx*inverse),(float)((long double)sy*inverse),(float)(inverse*(long double)sz)};
                }
            }
            Vec3 direction;trigger_target_arithmetic::activate(direction,finish,current);
            for(unsigned i=0;i<3;++i)equal((&direction.x)[i],(&expected.x)[i],"081C79CF / 081C7B7D live activation differences");
            for(float delta:{.01666667f,.13f,0.f,nan})for(float speed:{1.17f,-.37f,1e20f})
            {
                // 081C7468 retains delta*speed until each step lane's store.
                volatile long double scale=(long double)delta*speed;
                volatile float stepX=(float)(scale*(long double)direction.x),stepY=(float)(scale*(long double)direction.y),stepZ=(float)(scale*(long double)direction.z);
                const Vec3 step{stepX,stepY,stepZ},zero{0,0,0};
                const long double remaining=distance(current,finish),stepLength=distance(zero,step);
                const bool finished=stepLength>=remaining;
                Vec3 position=finish;
                if(!finished)position={(float)((long double)stepX+current.x),(float)((long double)stepY+current.y),(float)((long double)stepZ+current.z)};
                const auto result=trigger_target_arithmetic::translate(current,finish,direction,delta,speed);
                ++checks;failures+=result.finished!=finished;
                for(unsigned i=0;i<3;++i)equal((&result.position.x)[i],(&position.x)[i],"081C7537 unordered translation continues with step");
                const bool rotationFinished=scale>=std::fabs(remaining);
                ++checks;failures+=trigger_target_arithmetic::rotationFinished(current,finish,delta,speed)!=rotationFinished;
            }
        }
        for(float value:{359.999969f,-359.999969f,360.f,-360.f,720.f,-720.f,nan})
          for(float direction:{.13f,-.37f,1.17f})for(float speed:{.13f,1.17f})for(float delta:{.01666667f,1.17f})
        {
            // 081C7660/7668/766B retain both products and the sum.
            volatile long double product=(long double)direction*speed;product=product*delta;product=product+value;
            volatile float expected=(float)product;
            if(product>360.L)expected=(float)(product-360.L);
            if(-360.L>(long double)expected)expected=(float)((long double)expected+360.L);
            equal(trigger_target_arithmetic::rotate(value,direction,speed,delta),expected,"081C766D / 081C767F live positive-wrap and stored negative-wrap tests");
        }
        for(float delay:{0.f,0x1p-149f,-0x1p-149f,.13f,nan})for(float delta:{0.f,0x1p-149f,.13f,nan})
        {
            volatile long double left=(long double)delay-delta;float actual=delay;
            const bool ready=trigger_target_arithmetic::advanceDelay(actual,delta);
            ++checks;failures+=ready!=(0.L>=left);
            equal(actual,(float)left,"081C73A1 / 081C78DF delay copy after live comparison");
        }
    }
}
void uavSamples()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 positions[]={{1,2,3},{.13f,-.37f,1.17f},{16777216.f,1,0}};
    const float signs[][2]={{1,1},{-1,1},{1,-1},{-1,-1}};
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(float radius:{.1f,1.f,16777216.f,nan,1e20f})
        {
            volatile long double expanded=5.L+(long double)radius;
            volatile float radiusCopy=(float)expanded,square=(float)(expanded*expanded);
            float actualRadius;const auto actualLive=library_site_arithmetic::uavRadius(radius,actualRadius);
            equal(actualRadius,radiusCopy,"081CD565 sample-radius non-popping store");
            equal(bf2x87::store(bf2x87::mul(actualLive,actualLive)),square,"081CD56A square uses live radius");
            for(const auto& p:positions)for(float index:{0.f,1.f,2.f,16777216.f})for(const auto& sign:signs)for(float resolution:{1.f,3.7f})
            {
                volatile long double sum=(long double)square+index;
                long double result=root(sum);if(std::isnan(result)){volatile float argument=(float)sum;result=std::sqrt(argument);}
                volatile long double x=result*(long double)sign[0];x=x+(long double)p.x;
                volatile long double z=(long double)index/resolution;z=z*(long double)radiusCopy;z=z*(long double)sign[1];z=z+(long double)p.z;
                const auto actual=library_site_arithmetic::uavSample(p,actualRadius,square,resolution,index,sign[0],sign[1]);
                equal(actual.x,(float)x,"081CD620 sample X uses live root");equal(actual.y,p.y,"081CD602 copied sample Y");equal(actual.z,(float)z,"081CD633 sample Z chain");
            }
        }
        for(float maximum:{1.f,7.f,nan})for(long double candidate:{1.L+0x1p-25L,1.L,8.L,(long double)nan})
        {
            const long double selected=candidate>(long double)maximum?candidate:(long double)maximum;
            equal(library_site_arithmetic::uavHeight(maximum,bf2x87::wide(candidate)),(float)selected,"081CD5A5 / 081CD649 ordered live height selection");
        }
    }
}
void collisionProjection()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 vectors[]={{0,0,0},{1,0,0},{.13f,-.37f,1.17f},{1,1,0},{.00034526698f,0,0},
        {nan,1,2},{1e30f,-1e30f,1e30f},{INFINITY,0,0},{0x1p-74f,0,0}};
    const auto square=[](const Vec3& value){
        volatile long double x=(long double)value.x*value.x,y=(long double)value.y*value.y,z=(long double)value.z*value.z;
        volatile long double sum=x+y;sum=sum+z;return sum;
    };
    const auto magnitude=[](long double sum){long double out=root(sum);if(std::isnan(out)){volatile float arg=(float)sum;out=std::sqrt(arg);}return out;};
    for(int rounding:{FE_TONEAREST})
      for(const auto& contact:vectors)for(const auto& self:vectors)for(const auto& other:vectors)
    {
        std::fesetround(rounding);
        volatile long double yy=(long double)contact.y*contact.y,xx=(long double)contact.x*contact.x,zz=(long double)contact.z*contact.z;
        volatile long double length=yy+xx;length=length+zz;
        Vec3 projected[2]={{0,0,0},{0,0,0}};const Vec3 velocities[]={self,other};
        for(unsigned i=0;i<2;++i)
        {
            volatile float firstCopy=(float)length;
            const long double tested=i?std::fabs(length):std::fabs((long double)firstCopy);
            if(std::isnan(tested) || 0x1p-23L<tested)
            {
                volatile long double a=(long double)velocities[i].x*contact.x,b=(long double)velocities[i].y*contact.y,c=(long double)velocities[i].z*contact.z;
                volatile long double dot=a+b;dot=dot+c;volatile long double scale=dot/length;
                projected[i]={(float)((long double)contact.x*scale),(float)((long double)contact.y*scale),(float)(i?(long double)contact.z*scale:scale*(long double)contact.z)};
            }
        }
        long double a=magnitude(square(projected[0]));
        const long double secondSquared=square(projected[1]);long double b=root(secondSquared);
        if(std::isnan(b)){volatile float saved=(float)a;a=saved;volatile float arg=(float)secondSquared;b=std::sqrt(arg);}
        const bool expected=a>b,actual=collision_projection_arithmetic::selfProjectionFaster(self,other,contact);
        ++checks;if(actual!=expected){++failures;std::fprintf(stderr,"080DF5AF..080DF720 projection predicate %d != %d\n",actual,expected);}
    }
}
void collisionDirections()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{1,0,0},{.99999994f,0,0},{.13f,-.37f,1.17f},{0x1p-12f,0,0},
        {nan,1,2},{1e30f,-1e30f,1e30f},{INFINITY,0,0},{0x1p-74f,0,0},{-1,-1,-1}};
    const Vec3 positions[]={{1,2,3},{.13f,-.37f,1.17f},{16777216.f,1,0}};
    for(int rounding:{FE_TONEAREST})for(const auto& input:values)
    {
        std::fesetround(rounding);
        volatile long double xx=(long double)input.x*input.x,yy=(long double)input.y*input.y,zz=(long double)input.z*input.z;
        volatile long double sum=yy+xx;sum=zz+sum;volatile float difference=(float)(sum-1.L);
        Vec3 expected=input;
        if(!(0x1p-23L>std::fabs((long double)difference)))
        {
            if(0x1p-23L>std::fabs(sum))expected={0,0,0};
            else{
                long double length=root(sum);if(std::isnan(length)){volatile float arg=(float)sum;length=std::sqrt(arg);}
                volatile long double inverse=1.L/length;
                expected={(float)((long double)input.x*inverse),(float)((long double)input.y*inverse),(float)(inverse*(long double)input.z)};
            }
        }
        const auto actual=collision_direction_arithmetic::normal(input);
        for(unsigned i=0;i<3;++i)equal((&actual.x)[i],(&expected.x)[i],"080DD721 / 080DDAEA collision normalization stores");
        for(const auto& p:positions)
        {
            const auto contact=collision_direction_arithmetic::contact(input,p);
            for(unsigned i=0;i<3;++i){volatile long double sum=(long double)(&input.x)[i]+(&p.x)[i];equal((&contact.x)[i],(float)sum,"080DD7B2 / 080DDB82 collision contact stores");}
        }
    }
}
void landCollisionArithmetic()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{1,0,0},{.99999994f,0,0},{.13f,-.37f,1.17f},{0x1p-12f,0,0},
        {nan,1,2},{1e30f,-1e30f,1e30f},{INFINITY,0,0},{0x1p-74f,0,0},{-1,-1,-1}};
    const Vec3 positions[]={{1,2,3},{.13f,-.37f,1.17f},{16777216.f,1,0}};
    const auto normal=[](Vec3 value){
        volatile long double xx=(long double)value.x*value.x,yy=(long double)value.y*value.y,zz=(long double)value.z*value.z;
        volatile long double sum=yy+xx;sum=zz+sum;volatile long double difference=sum-1.L;
        if(!(0x1p-23L>std::fabs(difference)))
        {
            if(0x1p-23L>std::fabs(sum))return Vec3{0,0,0};
            long double length=root(sum);if(std::isnan(length)){volatile float arg=(float)sum;length=std::sqrt(arg);}
            volatile long double inverse=1.L/length;
            value={(float)((long double)value.x*inverse),(float)((long double)value.y*inverse),(float)(inverse*(long double)value.z)};
        }
        return value;
    };
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(const auto& value:values)
        {
            const auto expected=normal(value),actual=collision_direction_arithmetic::normal(value,false);
            for(unsigned i=0;i<3;++i)equal((&actual.x)[i],(&expected.x)[i],"080DDE78 / 080DDEE0 live unit difference");
            volatile long double xx=(long double)value.x*value.x,yy=(long double)value.y*value.y,zz=(long double)value.z*value.z;
            volatile long double sum=xx+yy;sum=sum+zz;volatile float speed=(float)root(sum);
            if(std::isnan(speed)){volatile float arg=(float)sum;speed=std::sqrt(arg);}
            equal(collision_impact_arithmetic::speed(value),speed,"080DDF62 stored speed root");
            for(const auto& n:values)
            {
                const auto other=normal(n);volatile long double y=(long double)expected.y*other.y,x=(long double)expected.x*other.x,z=(long double)expected.z*other.z;
                volatile long double dot=y+x;dot=dot+z;
                equal(collision_impact_arithmetic::incidence(actual,collision_direction_arithmetic::normal(n,false)),(float)std::fabs(dot),"080DDF45 live incidence dot");
            }
            for(const auto& p:positions)
            {
                const auto contact=collision_direction_arithmetic::contact(value,p,true);
                for(unsigned i=0;i<3;++i){volatile long double sum=(long double)(&value.x)[i]+(&p.x)[i];equal((&contact.x)[i],(float)sum,"080DE153..080DE159 Z-first contact publication");}
            }
        }
        for(float armor:{.13f,.37f,1.f,nan})for(float cosine:{0.f,.13f,1.f,nan})for(float speed:{0.f,.13f,1.17f,nan})
          for(float limit:{.1f,1.17f})for(bool soldier:{false,true})for(float material:{.37f,1e30f,nan})
        {
            const float angle=armor>cosine?armor:cosine;
            volatile long double excess=(long double)speed-limit;
            volatile float term=(float)(soldier?excess*(long double)speed:(long double)speed*speed);
            volatile long double product=(long double)angle*term;product=(long double)material*product;
            equal(collision_impact_arithmetic::angle(armor,cosine),angle,"080DE06F unordered angle selects incidence");
            equal(collision_impact_arithmetic::speedTerm(speed,limit,soldier),term,"080DE0A9 speed term after live subtraction/product");
            equal(collision_impact_arithmetic::damage(material,angle,term),(float)product,"080DE102 damage association and final store");
        }
    }
}
void objectCollisionArithmetic()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{.13f,-.37f,1.17f},{.99999994f,0,0},{3,4,5},{1e30f,-1e30f,1e30f},{nan,1,2},{INFINITY,0,0}};
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(float numerator:{-1.f,0.f,.13f,.3f,1.f,3.f,1e30f,nan})for(float denominator:{-1.f,0.f,.13f,1.f,INFINITY,nan})
        {
            volatile long double ratio=(long double)numerator/denominator;
            if(ratio>3.L)ratio=3.L;if(!(ratio>(long double).3f))ratio=(long double).3f;
            const float expected=denominator>0?(float)ratio:1.f;
            equal(collision_impact_arithmetic::massModifier(numerator,denominator),expected,"080DCCD7..080DCCE3 live mass clamp with unordered lower bound");
        }
        for(const auto& value:values)
        {
            volatile long double xx=(long double)value.x*value.x,yy=(long double)value.y*value.y,zz=(long double)value.z*value.z;
            volatile long double squared=xx+yy;squared=squared+zz;
            for(bool forward:{false,true})for(bool spilled:{false,true})
            {
                volatile long double sum=forward?xx+yy:yy+xx;sum=forward?sum+zz:zz+sum;
                volatile long double delta=sum-1.L;volatile float copy=(float)delta;
                Vec3 expected=value;
                if(!(0x1p-23L>std::fabs(spilled?(long double)copy:delta)))
                {
                    if(0x1p-23L>std::fabs(sum))expected={0,0,0};
                    else {
                        long double length=root(sum);if(std::isnan(length)){volatile float arg=(float)sum;length=std::sqrt(arg);}
                        volatile long double inverse=1.L/length;
                        expected={(float)((long double)value.x*inverse),(float)((long double)value.y*inverse),(float)(inverse*(long double)value.z)};
                    }
                }
                const auto actual=collision_direction_arithmetic::normal(value,spilled,forward);
                for(unsigned i=0;i<3;++i)equal((&actual.x)[i],(&expected.x)[i],"080DE30D / 080DE953 mixed live/stored normalizations");
            }
            for(float limit:{0.f,.13f,4.f,nan})
            {
                long double length=root(squared);if(std::isnan(length)){volatile float arg=(float)squared;length=std::sqrt(arg);}
                volatile long double excess=length-(long double)limit;
                volatile float expected=excess>0? (float)excess:0.f;
                equal(collision_impact_arithmetic::excessSpeed(value,limit),expected,"080DE453 live excess compare and unordered zero arm");
                for(float modifier:{.13f,1.17f,nan})for(bool cubic:{false,true})
                {
                    volatile long double power=(long double)expected*expected;if(cubic)power=power*(long double)expected;
                    power=(long double)modifier*power;
                    equal(collision_impact_arithmetic::objectSpeedTerm(expected,modifier,cubic),(float)power,"080DE556 speed modifier follows live power chain");
                }
            }
            volatile float first=(float)squared;
            for(const auto& second:values)
            {
                volatile long double x=(long double)second.x*second.x,y=(long double)second.y*second.y,z=(long double)second.z*second.z;
                volatile long double other=x+y;other=other+z;
                ++checks;if(collision_impact_arithmetic::overtakes(first,second)!=((long double)first>other)){
                    ++failures;std::fprintf(stderr,"080DEDC5 stored/live squared speed comparison\n");
                }
            }
        }
        for(float speed:{0.f,.13f,1.17f,1e30f,nan})for(float mass:{.3f,1.f,3.f,nan})for(float material:{.37f,1.f,nan})
        {
            volatile long double soldier=(long double)speed*mass;soldier=soldier*(long double)material;
            equal(collision_impact_arithmetic::soldierDamage(speed,mass,material),(float)soldier,"080DEBDD soldier products before damage store");
            for(float object:{0.f,1.f})for(float cosine:{0.f,.13f,1.f,nan})
            {
                volatile long double product=(long double)object*cosine;product=(long double)speed*product;
                product=product*(long double)mass;product=(long double)material*product;
                equal(collision_impact_arithmetic::objectDamage(material,object,cosine,speed,mass),(float)product,"080DE5D0 object products before damage store");
            }
        }
    }
}
void ropePull()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{1,0,0},{.99999994f,0,0},{.13f,-.37f,1.17f},{1e30f,-1e30f,1e30f},{nan,1,2},{0x1p-74f,0,0}};
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(const auto& start:values)for(const auto& end:values)for(bool spilled:{false,true})
        {
            volatile long double x=(long double)end.x-start.x,y=(long double)end.y-start.y,z=(long double)end.z-start.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,sum=xx+yy;sum=sum+zz;
            volatile long double delta=sum-1.L;volatile float copy=(float)delta;
            Vec3 expected{sx,sy,sz};
            if(!(0x1p-23L>std::fabs(spilled?(long double)copy:delta)))
            {
                if(0x1p-23L>std::fabs(sum))expected={0,0,0};
                else{
                    long double length=root(sum);if(std::isnan(length)){volatile float argument=(float)sum;length=std::sqrt(argument);}
                    volatile long double inverse=1.L/length;
                    expected={(float)((long double)sx*inverse),(float)((long double)sy*inverse),(float)((long double)sz*inverse)};
                }
            }
            const auto actual=rope_pull_arithmetic::normalized(response_arithmetic::difference(end,start),spilled);
            for(unsigned i=0;i<3;++i)equal((&actual.x)[i],(&expected.x)[i],"0817A40A / 0817A481 / 0817A542 rope signed normalization tests");
        }
        for(const auto& pull:values)for(const auto& segment:values)for(const auto& initial:values)
        {
            Vec3 actual=initial;rope_pull_arithmetic::addForce(actual,segment,pull);
            for(unsigned i=0;i<3;++i)
            {
                volatile long double sum=(long double)(&segment.x)[i]+(&pull.x)[i];
                volatile long double product=sum*(long double).08f;volatile float copy=(float)product;
                volatile long double force=(i==0?product:(long double)copy)+(long double)(&initial.x)[i];
                equal((&actual.x)[i],(float)force,"0817A5E1 / 0817A5EA / 0817A5F3 live X versus stored Y/Z force");
            }
        }
    }
}
void ropeAttachArithmetic()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{1,7,0},{-1,-2,0},{.99999994f,3,0},{.13f,-.37f,1.17f},{1e30f,-1e30f,1e30f},{nan,1,2},{.13f,3,-.37f}};
    for(int rounding:{FE_TONEAREST})for(const auto& value:values)
    {
        std::fesetround(rounding);
        Vec3 expected{value.x,0,value.z};
        volatile long double xx=(long double)value.x*value.x,zero=0,zz=(long double)value.z*value.z;
        volatile long double sum=xx+zero;sum=sum+zz;volatile float difference=(float)(sum-1.L);
        if(!(0x1p-23L>std::fabs((long double)difference)))
        {
            if(0x1p-23L>std::fabs(sum))expected={0,0,0};
            else{
                long double length=root(sum);if(std::isnan(length)){volatile float argument=(float)sum;length=std::sqrt(argument);}
                volatile long double inverse=1.L/length;
                expected={(float)((long double)value.x*inverse),(float)(0.L*inverse),(float)(inverse*(long double)value.z)};
            }
        }
        const auto actual=library_site_arithmetic::ropeHorizontal(value);
        for(unsigned i=0;i<3;++i)equal((&actual.x)[i],(&expected.x)[i],"0817B369..0817B442 horizontal normalization stores");
        float argument=expected.x;if(argument < -1.f)argument=-1.f;else if(argument>1.f)argument=1.f;
        const long double sine=library_policy_oracle::extended(x87ref::Op::Asinf,argument);
        volatile long double expectedAngle=sine*(long double)57.2957763671875f;
        if(expected.z<0)expectedAngle=180.L-expectedAngle;
        const auto angle=library_site_arithmetic::ropeYaw(actual);
        equal(bf2x87::store(angle),(float)expectedAngle,"0817B3EE..0817B40E live angle to 0817AF8A caller store");
        volatile float comparison=(float)expectedAngle;
        ++checks;if(bf2x87::quietGreater(angle,bf2x87::wide(comparison))!=(expectedAngle>(long double)comparison)){
            ++failures;std::fprintf(stderr,"0817B40E attach yaw retains extended fraction\n");
        }
    }
}
void ropeEntryArithmetic()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{1,0,0},{.99999994f,0,0},{.13f,-.37f,1.17f},{1e30f,-1e30f,1e30f},{nan,1,2},{16777216.f,1,0}};
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(const auto& position:values)for(const auto& midpoint:values)
        {
            volatile long double x=(long double)midpoint.x-position.x,y=(long double)midpoint.y-position.y,z=(long double)midpoint.z-position.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,sum=yy+xx;sum=sum+zz;
            volatile float distance=(float)root(sum);
            if(std::isnan(distance)){volatile float argument=(float)sum;distance=std::sqrt(argument);}
            const auto actual=library_site_arithmetic::entryDistance(midpoint,position);
            const auto centre=moment_arithmetic::ropeMidpoint(position,midpoint);
            const Vec3 inputs[]={position,midpoint};
            for(unsigned i=0;i<3;++i){
                volatile long double difference=(long double)(&inputs[1].x)[i]-(&inputs[0].x)[i];
                volatile long double half=difference*.5L;half=half+(long double)(&inputs[0].x)[i];
                equal((&centre.x)[i],(float)half,"081A519B..081A51EA midpoint live half-step");
            }
            equal(actual.delta.x,sx,"0817AB8E entry X copy");equal(actual.delta.y,sy,"0817AB7C entry Y copy");equal(actual.delta.z,sz,"0817AB83 entry Z copy");
            equal(actual.distance,distance,"0817AB97 stored distance before unordered fallback");
            volatile long double storedX=(long double)sx*sx,storedY=(long double)sy*sy,storedZ=(long double)sz*sz;
            volatile long double storedSum=storedX+storedY;storedSum=storedSum+storedZ;
            for(float radius:{.13f,1.17f,1e30f})
            {
                volatile long double square=(long double)radius*radius;
                const bool result=bf2x87::quietGreater(bf2x87::mul(bf2x87::wide(radius),bf2x87::wide(radius)),actual.storedSquare);
                ++checks;if(result!=(square>storedSum)){++failures;std::fprintf(stderr,"0817ABFD entry stored-lane radius comparison\n");}
            }
        }
        for(float x:{-.875f,-.1f,0.f,.1f,.875f})for(float z:{-1.f,1.f})for(float facing:{-.13f,0.f,359.f,nan})for(float distance:{.13f,1.17f,nan})
        {
            volatile long double angle=library_policy_oracle::extended(x87ref::Op::Asinf,x)*(long double)57.2957763671875f;
            if(z<0)angle=180.L-angle;if(angle<0)angle=angle+360.L;
            volatile long double difference=angle-(long double)facing;
            volatile long double score=std::fabs(difference)/100.L;score=score+(long double)distance;
            const auto result=library_site_arithmetic::entryScore(library_site_arithmetic::ropeYaw(Vec3{x,0,z}),facing,distance);
            equal(bf2x87::store(result),(float)score,"0817AEC2..0817AF25 live angle and score through winner store");
            volatile float saved=(float)score;
            for(float threshold:{saved,100.f}){
                ++checks;if(bf2x87::quietGreater(bf2x87::wide(threshold),result)!=((long double)threshold>score)){
                    ++failures;std::fprintf(stderr,"0817AF1A entry live winner comparison\n");
                }
            }
        }
    }
}
void bundleLaunch()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{1,0,0},{.99999994f,0,0},{.13f,-.37f,1.17f},{1e30f,-1e30f,1e30f},{nan,1,2},{16777216.f,1,0}};
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(float radius:{.13f,1.f,1e30f,nan})for(const auto& position:values)
        {
            volatile long double doubled=(long double)radius+radius;volatile float saved=(float)doubled;
            const float actual=bundle_launch_arithmetic::doubledRadius(radius);
            equal(actual,saved,"081D76A2 doubled radius before callback");
            volatile long double y=(long double)saved+position.y;
            equal(bundle_launch_arithmetic::raised(position,actual).y,(float)y,"081D76C4 raised position Y store");
        }
        for(const auto& position:values)for(const auto& rootPosition:values)
        {
            volatile long double x=(long double)position.x-rootPosition.x,y=(long double)position.y-rootPosition.y,z=(long double)position.z-rootPosition.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,sum=xx+yy;sum=sum+zz;volatile float difference=(float)(sum-1.L);
            Vec3 expected{sx,sy,sz};
            if(!(0x1p-23L>std::fabs((long double)difference)))
            {
                if(0x1p-23L>std::fabs(sum))expected={0,0,0};
                else{
                    long double length=root(sum);if(std::isnan(length)){volatile float argument=(float)sum;length=std::sqrt(argument);}
                    volatile long double inverse=1.L/length;
                    expected={(float)((long double)sx*inverse),(float)((long double)sy*inverse),(float)(inverse*(long double)sz)};
                }
            }
            const auto actual=bundle_launch_arithmetic::launch(position,rootPosition);
            for(unsigned i=0;i<3;++i){volatile long double product=(long double)(&expected.x)[i]*10.L;equal((&actual.x)[i],(float)product,"081D770E..081D777C signed unit test and launch stores");}
        }
    }
}
void ladderCollision()
{
    using namespace ladder_collision_arithmetic;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{-0.f,-0.f,-0.f},{.99999994f,0,0},{.13f,-.37f,1.17f},{1e30f,-1e30f,1e30f},{nan,1,2},{0,0x1p64f,0},{0,-0x1p64f,0}};
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(const auto& start:values)for(const auto& offset:values)for(float up:{.13f,1.7f,-0x1p64f,0x1p64f,nan})for(bool container:{false,true})
        {
            volatile long double x=(long double)start.x+offset.x,y=(long double)start.y+offset.y,z=(long double)start.z+offset.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            if(container){sx=(float)(x+0.L);sy=(float)(y+(long double)up);sz=(float)(z+0.L);}
            volatile long double vertical=(long double).2f+up;vertical=y+vertical;
            volatile long double tx=x+0.L,tz=0.L+z;
            Vec3 actualStart,actualDirection;upRay(start,offset,up,container,actualStart,actualDirection);
            const Vec3 expectedStart{sx,sy,sz},expectedDirection{(float)(tx-(long double)sx),(float)(vertical-(long double)sy),(float)(tz-(long double)sz)};
            const auto second=secondStart(start,up);
            for(unsigned i=0;i<3;++i){
                equal((&actualStart.x)[i],(&expectedStart.x)[i],"08189DD2..08189E31 up-ray start stores");
                equal((&actualDirection.x)[i],(&expectedDirection.x)[i],"08189E6C..08189EA5 (.2 + up) association and live target");
                volatile long double secondValue=(i==1?(long double)up:0.L)+(long double)(&start.x)[i];
                equal((&second.x)[i],(float)secondValue,"0818A34C..0818A38A second ray adds zero lanes");
            }
        }
        for(const auto& forward:values)for(float scale:{.13f,.75f,nan})
        {
            Vec3 expected{-forward.x,-forward.y,-forward.z};
            volatile long double x=expected.x,y=expected.y,z=expected.z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,sum=xx+yy;sum=sum+zz;volatile float delta=(float)(sum-1.L);
            if(!(0x1p-23L>std::fabs((long double)delta)))
            {
                if(0x1p-23L>std::fabs(sum))expected={0,0,0};
                else{
                    long double length=root(sum);if(std::isnan(length)){volatile float argument=(float)sum;length=std::sqrt(argument);}
                    volatile long double inverse=1.L/length;
                    expected={(float)(x*inverse),(float)(y*inverse),(float)(inverse*z)};
                }
            }
            const auto actual=away(forward,scale);
            for(unsigned i=0;i<3;++i){volatile long double product=(long double)(&expected.x)[i]*scale;equal((&actual.x)[i],(float)product,"08189B48..08189BCF away normalization and offset stores");}
        }
        for(const auto& start:values)for(const auto& end:values)
        {
            volatile long double x=(long double)end.x-start.x,y=(long double)end.y-start.y,z=(long double)end.z-start.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,sum=yy+xx;sum=zz+sum;volatile float difference=(float)(sum-1.L);
            Vec3 expected{sx,sy,sz};
            if(!(0x1p-23L>std::fabs((long double)difference)))
            {
                if(0x1p-23L>std::fabs(sum))expected={0,0,0};
                else{
                    long double length=root(sum);if(std::isnan(length)){volatile float argument=(float)sum;length=std::sqrt(argument);}
                    volatile long double inverse=1.L/length;
                    expected={(float)((long double)sx*inverse),(float)((long double)sy*inverse),(float)(inverse*(long double)sz)};
                }
            }
            const auto actual=traversal_arithmetic::normalisedDifference(end,start);
            for(unsigned i=0;i<3;++i)equal((&actual.x)[i],(&expected.x)[i],"0818918E..081894CB ladder mount live differences and Z-first norm");
        }
        for(float distance:{-.13f,0.f,.37f,1e30f,nan})for(float span:{.13f,1.8f,0.f,nan})for(float minimum:{.3f,1.f,nan})
        {
            volatile long double quotient=(long double)distance/span,candidate=1.L-quotient;
            const float expected=candidate>(long double)minimum?(float)candidate:minimum;
            equal(fallbackFactor(distance,span,minimum),expected,"08189FF3 non-popping quotient and unordered factor clamp");
        }
        for(const auto& forward:values)for(const auto& offset:values)for(float factor:{.13f,.75f,nan})for(float scale:{.37f,1e30f})
        {
            Mat4 transform{};transform.m[8]=forward.x;transform.m[9]=forward.y;transform.m[10]=forward.z;
            const auto actual=fallbackDirection(transform,offset,factor,scale);
            volatile long double product=(long double)factor*scale;
            for(unsigned i=0;i<3;++i){volatile long double lane=i==2?product*(long double)forward.z:(long double)(&forward.x)[i]*product;lane=lane-(long double)(&offset.x)[i];equal((&actual.x)[i],(float)lane,"0818A03E..0818A084 fallback forward remains live");}
        }
        for(float bottom:{-.13f,0.f,1e30f,nan})for(float marginal:{.05f,1.f,nan})for(float y:{.13f,1.17f,nan})for(float top:{.37f,1e30f,nan})
        {
            volatile float lower=(float)((long double)bottom+marginal),dropped=(float)((long double)y-1.L);
            const float upper=dropped>top?top:dropped,expected=upper>lower?upper:lower;
            equal(snapLower(bottom,marginal),lower,"08189A11 snap lower store");equal(snapDropped(y),dropped,"08189A1C snap dropped-Y store");
            equal(snapHeight(lower,dropped,top),expected,"08189A34..08189A4C snap quiet ordered selections");
        }
        Mat4 input{};const unsigned signaling=opaque(0x7f800001u);
        for(float& lane:input.m)std::memcpy(&lane,&signaling,4);
        const Mat4 copied=exitTransform(input);
        for(unsigned i=0;i<16;++i)equalBits(bits(copied.m[i]),i%4==0?signaling|0x00400000u:signaling,
            "0818A2A9..0818A326 ladder exit matrix FLDS/FSTPS quieting");
        for(bool front:{false,true}){
            std::feclearexcept(FE_ALL_EXCEPT);const bool refused=refusesFacing(bf2x87::wide(nan),front);
            equalBits(refused || (std::fetestexcept(FE_INVALID)!=0),0,
                "08189304..08189338 ladder unordered facing refusal or invalid flag");
        }
        for(const auto& a:values)for(const auto& b:values)for(bool front:{false,true})
        {
            volatile long double x=(long double)a.x*b.x,y=(long double)a.y*b.y,z=(long double)a.z*b.z;
            volatile long double facing=y+x;facing=facing+z;
            const bool expected=(facing<.5L && front)||(facing>-.5L && !front);
            equalBits(refusesFacing(traversal_arithmetic::dot(a,b),front),expected,
                "08189304..08189338 ladder facing selection");
        }
    }
}
void engineSway()
{
    using namespace dice::hfe::engine_sway_arithmetic;
    unsigned durationDifferences=0, phaseDifferences=0;
    for(int rounding : {FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(int gear : {1,2,4,7,16777218})
            for(float first : {.1234567f,.7f,13.1f})
                for(float last : {.0314159f,.99999994f,137.9f})
                {
                    const float integer=static_cast<float>(gear-1), gearValue=static_cast<float>(gear);
                    // 083F2397 CVTSI2SS, 083F23A6 FDIVS, then FSUB/FMUL/FADD;
                    // only 083F23BE stores the duration as binary32.
                    volatile long double factor=(long double)integer/5.0L;
                    volatile long double difference=(long double)last-first;
                    volatile long double product=factor*difference;
                    volatile float time=(float)((long double)first+product);
                    const float actualTime=duration(integer,first,last);
                    equal(actualTime,time,"083F23BE sway duration");
                    volatile float oldFactor=integer*.2f;
                    volatile float oldDifference=last-first;
                    volatile float oldProduct=oldFactor*oldDifference;
                    volatile float oldTime=first+oldProduct;
                    durationDifferences+=bits(time)!=bits(oldTime);
                    // 083F23F2..083F23FB retains the amplitude across FSTS.
                    difference=(long double)last-first;
                    product=difference*(long double)gearValue;
                    product=product+(long double)first;
                    volatile long double liveAmplitude=product*(long double)time;
                    volatile float copy=(float)liveAmplitude;
                    for(bool down : {false,true}) for(bool on : {false,true})
                    {
                        volatile long double selected=down ? liveAmplitude*.5L :
                            on ? (long double)copy : 0.0L*(long double)copy;
                        equal(amplitude(gearValue,first,last,time,down,on),(float)selected,
                              "083F23FB / 083F2408 sway amplitude");
                    }
                    // 083F2429 consumes the exact remainder; 083F2432..083F243D
                    // interpolate frequency live before the 083F2441 argument store.
                    for(float remainder : {.0001234567f,.1234567f,6.125f})
                    {
                        volatile long double scaled=(long double)remainder*(long double).85000002f;
                        difference=(long double)last-first;
                        product=difference*(long double)gearValue;
                        volatile long double frequency=product+(long double)first;
                        volatile float argument=(float)(scaled*frequency);
                        equal(phase(remainder,gearValue,first,last),argument,"083F2441 sinf argument");
                        volatile float oldFrequency=gearValue*oldDifference;
                        oldFrequency=first+oldFrequency;
                        volatile float oldScaled=remainder*.85000002f;
                        volatile float oldArgument=oldScaled*oldFrequency;
                        phaseDifferences+=bits(argument)!=bits(oldArgument);
                    }
                }
    }
    ++checks; failures+=!durationDifferences;
    ++checks; failures+=!phaseDifferences;
    std::fesetround(FE_TONEAREST);
    // 083F23FB may overflow its non-popping float copy while the live value
    // still halves to a finite 083F2408 amplitude. Engine-off uses the copy.
    volatile long double large=(long double)3e38f*1.5L;
    volatile float half=(float)(large*.5L);
    equal(amplitude(2,3e38f,3e38f,1.5f,true,false),half,"083F2408 live downshift after overflowed copy");
    equal(amplitude(2,3e38f,3e38f,1.5f,false,false),std::numeric_limits<float>::quiet_NaN(),
          "083F245C engine-off zero times overflowed copy");
    const float nan=std::numeric_limits<float>::quiet_NaN();
    equal(amplitude(2,nan,1,1,false,false),nan,"083F245C zero times unordered amplitude");
    equal(amplitude(2,1,1,1,false,false),0,"083F245C engine off");
}
void engineNoise()
{
    using namespace dice::hfe::engine_sway_arithmetic;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    for(int rounding : {FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(float rpm : {0.0f,.1234567f,1.31f}) for(float material : {.1f,1.37f,10.0f})
            for(float wheel : {.06f,.1234567f})
                for(Vec3 velocity : {Vec3{.13f,-.37f,13.7f},Vec3{1e30f,0,0},Vec3{nan,0,0}})
                {
                    // 083F2122..083F216A: reciprocal, (.1*material)*wheel,
                    // multiply in that order; squared velocity has no stores.
                    volatile long double denominator=(long double)rpm*5.0L;
                    denominator=denominator+1.0L;
                    volatile long double reciprocal=6.5L/denominator;
                    volatile long double amount=(long double).1f*material;
                    amount=amount*(long double)wheel; amount=reciprocal*amount;
                    volatile long double xx=(long double)velocity.x*velocity.x;
                    volatile long double yy=(long double)velocity.y*velocity.y;
                    volatile long double zz=(long double)velocity.z*velocity.z;
                    volatile long double squared=xx+yy; squared=squared+zz;
                    volatile long double speed=root(squared);
                    if(std::isnan(speed))
                    {
                        // 083F2333 / 083F2336: gain and root argument spill separately.
                        volatile float saved=(float)amount, argument=(float)squared;
                        amount=saved; speed=std::sqrt(argument);
                    }
                    const auto parameters=noiseParameters(rpm,material,wheel,velocity);
                    for(float draw : {2.0f,123456.0f,16777216.0f})
                    {
                        volatile long double low=amount*(long double)-.30000001f;
                        volatile long double range=amount-low;
                        volatile long double unit=(long double)draw*(long double)0.000000059604645f;
                        volatile long double value=range*unit; value=value+low;
                        equal(noise(parameters,draw),(float)value,"083F2249 noise field");
                        // 083F219F FDIVS 30, then *23,+2,-0; second draw scales
                        // before the stored countdown and SSE truncation.
                        volatile long double base=speed/30.0L; base=base*23.0L;
                        base=base+2.0L; base=base-0.0L;
                        value=base*unit; value=value+0.0L;
                        volatile float stored=(float)value;
                        int expected;
                        __asm__ volatile("cvttss2si %1,%0":"=r"(expected):"m"(stored));
                        ++checks; failures+=countdown(parameters,draw)!=expected;
                    }
                }
    }
}
void lightDirection()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    for(int rounding : {FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(Vec3 input : {Vec3{0,0,0},Vec3{1,.000245f,0},Vec3{.1234567f,-.37f,1.13f},
                         Vec3{1e30f,2e30f,-1e30f},Vec3{nan,0,0},Vec3{0x1p-12f,0,0}})
        {
            // 082B09F6..082B0A20: X/Y/Z copies, (y*y+x*x)+z*z live;
            // the near-unit difference alone is stored as float before FABS.
            volatile long double xx=(long double)input.x*input.x;
            volatile long double yy=(long double)input.y*input.y;
            volatile long double zz=(long double)input.z*input.z;
            volatile long double squared=yy+xx;squared=squared+zz;
            const Vec3 expected=normalize(input,squared);
            Vec3 actual{};light_direction_arithmetic::set(actual,input);
            equal(actual.x,expected.x,"082B0A89 light direction x");
            equal(actual.y,expected.y,"082B0A97 light direction y");
            equal(actual.z,expected.z,"082B0A9A light direction z");
            actual=input;light_direction_arithmetic::set(actual,actual);
            equal(actual.x,expected.x,"082B09F6 aliased direction x");
            equal(actual.y,expected.y,"082B0A00 aliased direction y");
            equal(actual.z,expected.z,"082B0A07 aliased direction z");
        }
    }
}
void ragdollAxis()
{
    unsigned changedBranches=0;
    for(int rounding : {FE_TONEAREST,FE_DOWNWARD,FE_UPWARD,FE_TOWARDZERO})
    {
        std::fesetround(rounding);
        const unsigned defaultFailures=failures;
        for(Vec3 first : {Vec3{1,.000245f,0},Vec3{.99999994f,0,0},Vec3{.99999994f,.000245f,.000245f},
                         Vec3{.1234567f,-.37f,1.13f},Vec3{0,0,0}})
            for(Vec3 second : {Vec3{0,0,0},Vec3{.1f,.13f,-.17f}})
            {
                // 083460D3..08346123: live differences, copied components and
                // live Z+(Y+X) square sum; signed near-unit float store before FABS.
                volatile long double x=(long double)first.x-second.x;
                volatile long double y=(long double)first.y-second.y;
                volatile long double z=(long double)first.z-second.z;
                volatile long double xx=x*x,yy=y*y,zz=z*z;
                volatile long double squared=yy+xx;squared=zz+squared;
                volatile float signedDifference=(float)(squared-1.0L);
                volatile float absoluteDifference=(float)std::fabs(squared-1.0L);
                changedBranches+=(0x1p-23f>std::fabs(signedDifference))!=(0x1p-23f>absoluteDifference);
                const Vec3 expected=normalize({(float)x,(float)y,(float)z},squared);
                const Vec3 actual=dice::anim::ragdoll_axis_arithmetic::normalised(
                    bf2x87::sub(bf2x87::wide(first.x),bf2x87::wide(second.x)),
                    bf2x87::sub(bf2x87::wide(first.y),bf2x87::wide(second.y)),
                    bf2x87::sub(bf2x87::wide(first.z),bf2x87::wide(second.z)));
                equal(actual.x,expected.x,"08346184 / 083462A4 axis x");
                equal(actual.y,expected.y,"08346192 / 083462B2 axis y");
                equal(actual.z,expected.z,"08346195 / 083462B5 axis z");
            }
        if(rounding!=FE_TONEAREST) {
            std::printf("ragdoll axis matched mode %d diagnostic: %u failures\n",rounding,failures-defaultFailures);
            failures=defaultFailures;
        }
    }
    std::fesetround(FE_TONEAREST);
    ++checks;failures+=!changedBranches;
}
void areaDistance()
{
    unsigned changedComparisons=0;
    for(int rounding : {FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(Vec3 from : {Vec3{0,0,0},Vec3{.13f,-.37f,.71f}})
            for(Vec3 to : {Vec3{1,1,0},Vec3{1,.99999994f,0},Vec3{0,0,0},Vec3{1e30f,1,0}})
            {
                // 081BEDEF..081BEE19 / 081C55B2..081C55DC: to-from
                // differences survive FSTS; Z+(Y+X) root survives the comparison.
                volatile long double x=(long double)to.x-from.x,y=(long double)to.y-from.y;
                volatile long double z=(long double)to.z-from.z;
                volatile long double xx=x*x,yy=y*y,zz=z*z;
                volatile long double sum=yy+xx;sum=zz+sum;
                const long double expected=root(sum);
                const auto actual=area_distance_arithmetic::distance(from,to);
                volatile float threshold=(float)expected;
                ++checks;failures+=bf2x87::lessEqual(actual,bf2x87::wide(threshold))!=(expected<=threshold);
                ++checks;failures+=bf2x87::greater(bf2x87::wide(threshold),actual)!=(threshold>expected);
                changedComparisons+=((float)expected<=threshold)!=(expected<=threshold);
                equal(bf2x87::store(actual),(float)expected,"081BEE50 winning distance store");
            }
    }
    ++checks;failures+=!changedComparisons;
}
void inheritedVelocity()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    for(int rounding : {FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(Vec3 velocity : {Vec3{3,4,0},Vec3{.1234567f,-.37f,1.13f},Vec3{0,0,0},Vec3{nan,0,0}})
            for(float maximum : {-1.0f,0.0f,1.17f,INFINITY,nan})
            {
                // 08340098..083400EF: component copies, live (Y+X)+Z
                // squares/root, ordered speed>maximum, live quotient for scaling.
                volatile long double xx=(long double)velocity.x*velocity.x;
                volatile long double yy=(long double)velocity.y*velocity.y;
                volatile long double zz=(long double)velocity.z*velocity.z;
                volatile long double sum=yy+xx;sum=sum+zz;
                volatile long double speed=root(sum);
                Vec3 expected=velocity;
                if(speed>maximum)
                {
                    volatile long double factor=(long double)maximum/speed;
                    expected={(float)((long double)velocity.x*factor),(float)((long double)velocity.y*factor),
                              (float)(factor*(long double)velocity.z)};
                }
                const Vec3 actual=dice::anim::simulation_arithmetic::inherited(velocity,maximum);
                equal(actual.x,expected.x,"083400DD inherited velocity x");
                equal(actual.y,expected.y,"083400EC inherited velocity y");
                equal(actual.z,expected.z,"083400EF inherited velocity z");
            }
    }
}
void supplyDirection()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 from[]={{0,0,0},{-.37f,.13f,-.01f},{1e30f,-1e30f,1e30f},{1,1,1}};
    const Vec3 to[]={{1,0,0},{.99999994f,0,0},{3,4,5},{1,1,1},{nan,1,2},{INFINITY,1,2}};
    for(int rounding:{FE_TONEAREST})
      for(const Vec3& origin:from)for(const Vec3& target:to)
    {
        std::fesetround(rounding);
        // 081BE4E8..081BE6CB: live differences and z+(y+x) squared;
        // signed near-unit float store; normalization reloads copied lanes.
        volatile long double x=(long double)target.x-origin.x,y=(long double)target.y-origin.y;
        volatile long double z=(long double)target.z-origin.z;
        volatile float fx=(float)x,fy=(float)y,fz=(float)z;
        volatile long double xx=x*x,yy=y*y,zz=z*z,sum=yy+xx,squared=zz+sum;
        const Vec3 expected=normalize(Vec3{fx,fy,fz},squared);
        const Vec3 actual=area_distance_arithmetic::direction(origin,target);
        equal(actual.x,expected.x,"081BE6AD supply direction x");
        equal(actual.y,expected.y,"081BE6C5 supply direction y");
        equal(actual.z,expected.z,"081BE6CB supply direction z");
    }
}
void collisionFrame()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    unsigned changed=0;
    const Vec3 inputs[]={{0,1,0},{0,0,0},{.37f,.13f,1.17f},{1,1,1},
                         {1e20f,-1e20f,.1f},{nan,1,2},{.99999994f,0,0}};
    for(int rounding:{FE_TONEAREST})
      for(const Vec3& up:inputs)for(const Vec3& normal:inputs)
    {
        std::fesetround(rounding);
        // 080DF126..080DF30B: live dot and cross products. The up-axis
        // magnitude comparison stores float; the cross-axis magnitude does not.
        const auto axis=[](long double x,long double y,long double z,bool upAxis) {
            volatile float fx=(float)x,fy=(float)y,fz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,sum=yy+xx,squared=sum+zz;
            volatile float difference=upAxis ? (float)std::fabs(squared-1.0L) : (float)(squared-1.0L);
            if(1.1920928955078125e-7f>std::fabs(difference))return Vec3{fx,fy,fz};
            volatile long double magnitude=std::fabs(squared);
            if(upAxis){volatile float copy=(float)magnitude;magnitude=copy;}
            if(1.1920928955078125e-7f>magnitude)return Vec3{0,0,0};
            volatile long double inverse=1.0L/root(squared);
            return Vec3{(float)((long double)fx*inverse),(float)((long double)fy*inverse),
                        (float)(inverse*(long double)fz)};
        };
        dice::hfe::Mat4 actual={},expected={};
        actual.m[0]=actual.m[5]=actual.m[10]=actual.m[15]=1;
        expected=actual;
        volatile long double dx=(long double)up.x*normal.x,dy=(long double)up.y*normal.y;
        volatile long double dz=(long double)up.z*normal.z,dot=dy+dx;dot=dot+dz;
        if(!(std::fabs(dot)>0.99989998f))
        {
            const Vec3 y=axis(up.x,up.y,up.z,true);
            volatile long double a=(long double)normal.y*up.z,b=(long double)normal.z*up.y,cx=a-b;
            a=(long double)normal.z*up.x;b=(long double)normal.x*up.z;volatile long double cy=a-b;
            a=(long double)normal.x*up.y;b=(long double)normal.y*up.x;volatile long double cz=a-b;
            const Vec3 x=axis(cx,cy,cz,false);
            const Vec3 premature=axis((float)cx,(float)cy,(float)cz,false);
            changed+=(bits(x.x)!=bits(premature.x) || bits(x.y)!=bits(premature.y) || bits(x.z)!=bits(premature.z)) &&
                     !(std::isnan(x.x)||std::isnan(x.y)||std::isnan(x.z));
            expected.m[0]=x.x;expected.m[1]=x.y;expected.m[2]=x.z;
            expected.m[4]=y.x;expected.m[5]=y.y;expected.m[6]=y.z;
            a=(long double)x.y*up.z;b=(long double)x.z*up.y;expected.m[8]=(float)(a-b);
            a=(long double)x.z*up.x;b=(long double)x.x*up.z;expected.m[9]=(float)(a-b);
            a=(long double)x.x*up.y;b=(long double)x.y*up.x;expected.m[10]=(float)(a-b);
        }
        collision_frame_arithmetic::build(actual,up,normal);
        for(unsigned i=0;i<16;++i)equal(actual.m[i],expected.m[i],"080DF0B0 collision frame");
    }
    ++checks;failures+=!changed;
}
void effectMotion()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    for(int rounding:{FE_TONEAREST})
      for(Vec3 speed:{Vec3{0,0,0},Vec3{3,4,0},Vec3{.13f,-.37f,1.17f},Vec3{.99999994f,0,0},
                      Vec3{1e20f,1e20f,1e20f},Vec3{nan,1,2},Vec3{INFINITY,1,2}})
    {
        std::fesetround(rounding);
        // 081FA152..081FA299: two live roots, then float magnitude.
        volatile long double xx=(long double)speed.x*speed.x,yy=(long double)speed.y*speed.y;
        volatile long double zz=(long double)speed.z*speed.z,sum=yy+xx;sum=sum+zz;
        volatile long double first=root(sum),second=root(first);
        volatile float magnitude=(float)second;
        equal(effect_motion_arithmetic::magnitude(speed),magnitude,"081FA183 fourth-root magnitude");
        const Vec3 expected=normalize(speed,sum);
        effect_motion_arithmetic::normalize(speed);
        equal(speed.x,expected.x,"081FA266 normalized speed x");
        equal(speed.y,expected.y,"081FA274 normalized speed y");
        equal(speed.z,expected.z,"081FA277 normalized speed z");
    }
    dice::hfe::Mat4 matrix={};
    for(unsigned i=0;i<16;++i)matrix.m[i]=float(i)*.1234567f-.37f;
    for(int rounding:{FE_TONEAREST})
      for(float exceptional:{.17f,1e30f,nan,INFINITY})
        for(float distance:{0.0f,.1234567f,3.0f,1e30f})
    {
        std::fesetround(rounding);matrix.m[0]=exceptional;
        // 08202B1D..08202B96: keep zero products and the listed association.
        volatile long double a=(long double)matrix.m[4]*-1.0L,b=(long double)matrix.m[0]*0.0L;
        volatile long double c=(long double)matrix.m[8]*0.0L,outX=a+b;outX=outX+c;outX=outX*distance;
        a=(long double)matrix.m[5]*-1.0L;b=(long double)matrix.m[1]*0.0L;c=(long double)matrix.m[9]*0.0L;
        volatile long double outY=a+b;outY=c+outY;outY=outY*distance;
        a=-1.0L*matrix.m[6];b=0.0L*matrix.m[2];c=0.0L*matrix.m[10];
        volatile long double outZ=a+b;outZ=c+outZ;outZ=outZ*distance;
        const Vec3 actual=effect_motion_arithmetic::downDirection(matrix,distance);
        equal(actual.x,(float)outX,"08202B74 ground ray direction x");
        equal(actual.y,(float)outY,"08202B93 ground ray direction y");
        equal(actual.z,(float)outZ,"08202B96 ground ray direction z");
    }
}
void effectProperties()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    EffectProperties properties;unsigned liveDifferences=0;
    for(int rounding:{FE_TONEAREST})
      for(const dice::hfe::Vec2 range:{dice::hfe::Vec2{0,1},dice::hfe::Vec2{1,0},dice::hfe::Vec2{.13f,1.17f},
                                     dice::hfe::Vec2{1.17f,.13f},dice::hfe::Vec2{1,1},dice::hfe::Vec2{nan,1},
                                     dice::hfe::Vec2{0,nan},dice::hfe::Vec2{-INFINITY,INFINITY}})
        for(float value:{-.37f,0.0f,.13f,.7f,1.0f,1.17f,INFINITY,nan})
    {
        std::fesetround(rounding);
        // 081FDB60..081FDBE0: neither ramp nor descending complement spills.
        volatile long double v=value,low=range.x,high=range.y,expected;
        if(high>low)
        {
            if(v>=high)expected=1;
            else if(low>v)expected=0;
            else {
                volatile long double numerator=v-low,denominator=high-low;
                expected=numerator/denominator;
                if(expected<0)expected=0;else if(expected>1)expected=1;
            }
        }
        else if(v>=low)expected=0;
        else if(high>v)expected=1;
        else {
            volatile long double numerator=v-high,denominator=low-high,ramp=numerator/denominator;
            if(ramp<0)ramp=0;else if(ramp>1)ramp=1;
            expected=1.0L-ramp;
        }
        const auto actual=properties.updateVar(value,range);
        volatile float rounded=(float)expected;
        equal(bf2x87::store(actual),rounded,"081FDB98 effect ramp return at caller float store");
        ++checks;failures+=bf2x87::less(actual,bf2x87::wide(rounded))!=(expected<rounded);
        ++checks;failures+=bf2x87::greater(actual,bf2x87::wide(rounded))!=(expected>rounded);
        liveDifferences+=(expected<rounded || expected>rounded);
    }
    ++checks;failures+=!liveDifferences;
    for(int rounding:{FE_TONEAREST})
      for(const dice::hfe::Vec2 range:{dice::hfe::Vec2{0,1},dice::hfe::Vec2{.13f,1.17f},
                                     dice::hfe::Vec2{1e30f,-1e30f},dice::hfe::Vec2{0,nan}})
        for(float factor:{0.0f,.1234567f,.99999994f,1.13f,nan})
    {
        std::fesetround(rounding);const float factors[]={factor,.37f,.71f,.13f,.93f,1.17f};
        volatile long double expected=(long double)range.y-range.x;
        for(unsigned index:{0u,3u,4u,2u,1u,5u})expected=expected*factors[index];
        expected=expected+range.x;
        const auto actual=effect_motion_arithmetic::property(range,factors);
        equal(bf2x87::store(actual),(float)expected,"081FB776 live property product");
        if(expected<0)expected=0;else if(expected>1)expected=1;
        equal(bf2x87::store(effect_motion_arithmetic::clampUnit(actual)),(float)expected,"081FB7F7 sound clamp preserves unordered");
    }
}
void animationFrames()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();unsigned differences=0;
    for(int rounding:{FE_TONEAREST})
      for(float time:{-1.13f,-.1234567f,-.00000001f,0.0f,.99999994f,1.13f,nan})
        for(float inverse:{.37f,.99999994f,1.0f,1.17f})for(int count:{0,1,2,31,65535})for(bool loops:{false,true})
    {
        std::fesetround(rounding);
        // 0833949A..083394FA, 0833983C..083398CB: live phase comparison,
        // float modff input, live negative-fraction correction and scaled input.
        volatile long double phase=(long double)time*inverse;
        float fraction=0;int first=-1,second=-1;const int span=loops?count:count-1;
        if(!loops){if(phase>=1){fraction=1;first=count-2;second=count-1;}
                   else if(phase<=0){fraction=0;first=0;second=1;}}
        if(first==-1)
        {
            float integral;volatile float phaseCopy=(float)phase;
            volatile long double remainder=::modff(phaseCopy,&integral);
            if(remainder<0)remainder=remainder+1.0L;
            volatile float spanCopy=(float)span,scaled=(float)(remainder*spanCopy);
            fraction=::modff(scaled,&integral);
            first=std::isnan(integral)?std::numeric_limits<int>::min():int(integral);
            if(first>=count)first=0;
            second=first+1;if(second>=count)second=0;
            const float oldRemainder=(float)remainder;
            differences+=bits(scaled)!=bits(oldRemainder*spanCopy) && !std::isnan(scaled);
        }
        float actualLast=-100,actualFraction=.37f;int actualFirst=77,actualSecond=78;
        dice::anim::sample_arithmetic::frames(time,inverse,count,loops,actualLast,actualFirst,actualFraction,actualSecond);
        equal(actualLast,time,"083394B1 last-time store");equal(actualFraction,fraction,"0833987A frame fraction store");
        ++checks;failures+=actualFirst!=first;++checks;failures+=actualSecond!=second;
    }
    ++checks;failures+=!differences;
    float last=.13f,fraction=.37f;int first=7,second=8;
    dice::anim::sample_arithmetic::frames(.13f,1,31,true,last,first,fraction,second);
    ++checks;failures+=first!=7 || second!=8 || fraction!=.37f;
}
void animationInterpolation()
{
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{.13f,-.37f,1.17f},{1000.1f,-1000.1f,.00001f},{nan,1,2}};
    unsigned differences=0;
    for(int rounding:{FE_TONEAREST})
      for(const Vec3& a:values)for(const Vec3& b:values)for(float fraction:{0.0f,.1234567f,.99999994f,1.17f})
    {
        std::fesetround(rounding);
        volatile long double dx=(long double)a.x-b.x,dy=(long double)a.y-b.y,dz=(long double)a.z-b.z;
        volatile float xCopy=(float)dx;
        const bool same=std::fabs(xCopy)<=0x1p-23f && std::fabs(dy)<=0x1p-23f && std::fabs(dz)<=0x1p-23f;
        ++checks;failures+=dice::anim::sample_arithmetic::same(a,b)!=same;
        Vec3 actual;dice::anim::sample_arithmetic::interpolate(actual,a,b,fraction);
        const float av[]={a.x,a.y,a.z},bv[]={b.x,b.y,b.z},out[]={actual.x,actual.y,actual.z};
        for(unsigned i=0;i<3;++i)
        {
            // 08339686..083396D7: live difference/product, copied base lane.
            volatile long double difference=(long double)bv[i]-av[i],product=difference*fraction;
            volatile long double sum=product+av[i];volatile float expected=(float)sum;
            equal(out[i],expected,"083396D2 interpolated translation store");
            differences+=bits(expected)!=bits(av[i]+(bv[i]-av[i])*fraction) && !std::isnan(expected);
        }
    }
    ++checks;failures+=!differences;
    for(int rounding:{FE_TONEAREST})
      for(float jitter:{0.0f,.1234567f,1e30f})for(float scale:{.37f,1.17f})for(int draw:{0,1,127,255,32767})
        for(bool y:{false,true})
    {
        std::fesetround(rounding);volatile long double product=(long double)jitter*scale;
        volatile float amplitude=(float)product;const int integer=draw%256-128;
        volatile float sample=(float)integer;
        volatile long double offset=y?(long double)sample*amplitude:(long double)amplitude*sample;
        offset=y?0x1p-8L*offset:offset*0x1p-8L;
        volatile float expected=(float)(offset+.13f);
        const float actualAmplitude=dice::anim::sample_arithmetic::amplitude(jitter,scale);
        equal(actualAmplitude,amplitude,"08339737 jitter amplitude store");
        equal(dice::anim::sample_arithmetic::jitter(.13f,actualAmplitude,draw,y),expected,"08339781 jitter coordinate store");
    }
}
void compressedAnimation()
{
    const unsigned precision[]={0,1,7,15,24,30,31,32,255};
    // Signed denominator values produced by SHL/DEC/CVTSI2SS at 0833ECBD..0833ECC5.
    const int denominators[]={0,1,127,32767,16777215,1073741823,2147483647,0,2147483647};
    unsigned differences=0;
    for(int rounding:{FE_TONEAREST})for(bool constant:{false,true})
      for(unsigned p=0;p<9;++p)
    {
        std::fesetround(rounding);
        unsigned short samples[28];dice::anim::BoneData bone={};
        for(unsigned channel=0;channel<7;++channel)
        {
            samples[4*channel]=constant?0x0282:0x0201;
            samples[4*channel+1]=static_cast<unsigned short>(int(channel)*1234-3000);
            samples[4*channel+2]=0x0201;
            samples[4*channel+3]=static_cast<unsigned short>(3000-int(channel)*1571);
            if(channel<6)bone.channelEnd[channel]=static_cast<unsigned short>(4*(channel+1));
        }
        bone.samples=samples;
        dice::anim::CompressedAnim animation{2,1,static_cast<unsigned char>(precision[p]),&bone};
        volatile float denominator=(float)denominators[p];
        for(int frame=0;frame<2;++frame)
        {
            float expected[7];
            for(int channel=0;channel<7;++channel)
            {
                // 0833ECD5..0833ECFF: live translation reciprocal, fixed float
                // rotation scale, signed sample converted to float then multiplied.
                volatile long double scale=1.0L/denominator;
                if(channel<=3)scale=0x1.0002p-15f;
                const short sample=static_cast<short>(samples[4*channel+(constant?1:1+2*frame)]);
                volatile float integerCopy=(float)sample;
                volatile long double value=scale*integerCopy;expected[channel]=(float)value;
                const auto actual=animation.GetValue(0,frame,channel);
                equal(bf2x87::store(actual),expected[channel],"0833ECFF decoded sample at caller float store");
                ++checks;failures+=bf2x87::less(actual,bf2x87::wide(expected[channel]))!=(value<expected[channel]);
                ++checks;failures+=bf2x87::greater(actual,bf2x87::wide(expected[channel]))!=(value>expected[channel]);
                differences+=value<expected[channel] || value>expected[channel];
            }
            dice::hfe::Quat rotation;Vec3 translation;
            animation.GetQuat(0,frame,rotation);animation.GetTrans(0,frame,translation);
            const float actual[]={rotation.x,rotation.y,rotation.z,rotation.w,translation.x,translation.y,translation.z};
            for(unsigned channel=0;channel<7;++channel)equal(actual[channel],expected[channel],"0833EB8E/0833EBC0/0833EC11 component store");
        }
    }
    ++checks;failures+=!differences;
}
// Independent volatile destinations follow 081E40F0..081E47CB. The root
// instruction is executed directly; no production normalization helper is used.
Vec3 deathNormal(Vec3 saved,long double square)
{
    volatile long double delta=square-1.0L;
    volatile float unit=(float)delta;
    if(0x1p-23L>std::fabs(unit))return saved;
    if(0x1p-23L>std::fabs(square))return {0,0,0};
    long double length=root(square);
    if(std::isnan(length)){volatile float argument=(float)square;length=std::sqrt(argument);}
    volatile long double inverse=1.0L/length;
    volatile float x=(float)((long double)saved.x*inverse);
    volatile float y=(float)((long double)saved.y*inverse);
    volatile float z=(float)(inverse*(long double)saved.z);
    return {x,y,z};
}
void deathCamera()
{
    namespace actual=death_camera_arithmetic;
    const float nan=std::numeric_limits<float>::quiet_NaN(),inf=std::numeric_limits<float>::infinity();
    const Vec3 vectors[]={{0,0,0},{-0.f,-0.f,-0.f},{0x1p-149f,0,0},{.13f,.37f,1.17f},
        {1,.3f,0},{0,.3f,0},{1e30f,-1e30f,.13f},{-0x1p64f,.17f,0x1p64f},{nan,.3f,1},{inf,0,1}};
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(const Vec3& v:vectors)
        {
            volatile long double xx=(long double)v.x*v.x,yy=(long double)v.y*v.y,zz=(long double)v.z*v.z;
            volatile long double square=xx+yy;square=square+zz;
            ++checks;failures+=actual::first(v)!=(0.0L>=square);
            volatile long double zero=0.0L*.3f;
            volatile long double x=-(long double)v.x+zero,y=-(long double)v.y+.3f,z=-(long double)v.z+zero;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            xx=x*x;yy=y*y;zz=z*z;square=yy+xx;square=zz+square;
            Vec3 expected=deathNormal({sx,sy,sz},square),value=actual::wanted(v);
            equal(value.x,expected.x,"081E41F1/081E478D wanted X");
            equal(value.y,expected.y,"081E41FF/081E479C wanted Y");
            equal(value.z,expected.z,"081E4209/081E479F wanted Z");
            xx=(long double)v.x*v.x;yy=(long double)v.y*v.y;zz=(long double)v.z*v.z;
            square=yy+xx;square=square+zz;
            expected=deathNormal(v,square);value=actual::blended(v);
            equal(value.x,expected.x,"081E45A2 slerp X");equal(value.y,expected.y,"081E45B0 slerp Y");equal(value.z,expected.z,"081E45B3 slerp Z");
            for(const Vec3& t:vectors)
            {
                x=(long double)v.x-t.x;y=(long double)v.y-t.y;z=(long double)v.z-t.z;
                sx=(float)x;sy=(float)y;sz=(float)z;
                xx=x*x;yy=0.0L*0.0L;zz=z*z;square=xx+yy;square=zz+square;
                expected=deathNormal({sx,0,sz},square);value=actual::traced(v,t);
                equal(value.x,expected.x,"081E473B trace X");equal(value.y,expected.y,"081E4736 trace Y");equal(value.z,expected.z,"081E473F trace Z");
            }
        }
        for(float time:{-1.17f,-0.f,0x1p-149f,.13f,1.17f,1e30f,nan,inf})
          for(float stiffness:{-.37f,0.f,.17f,1.37f,1e30f,nan})
        {
            volatile long double product=(long double)time*stiffness;
            volatile float expected=(float)(0>product?0.0L:(product>1?1.0L:product));
            equal(actual::turn(time,stiffness),expected,"081E42DB live turn clamp");
            for(const Vec3& old:vectors)
            {
                const Vec3 target{.17f,1.37f,-.1234567f};
                volatile long double factor=product>1?1.0L:product;
                volatile long double x=(long double)target.x-old.x,y=(long double)target.y-old.y,z=(long double)target.z-old.z;
                volatile float dx=(float)x,dy=(float)y,dz=(float)z;
                x=x*factor;y=y*factor;z=factor*z;dx=(float)x;dy=(float)y;dz=(float)z;
                volatile float ex=(float)((long double)old.x+x),ey=(float)(y+old.y),ez=(float)(z+old.z);
                const Vec3 value=actual::anchor(old,target,time,stiffness);
                equal(value.x,ex,"081E4407 anchor X");equal(value.y,ey,"081E4409 anchor Y");equal(value.z,ez,"081E440C anchor Z");
            }
        }
        for(float maximum:{.13f,1.17f,1e30f,nan})for(float previous:{-.37f,.17f,1.37f,inf})
          for(float turn:{0.f,.13f,.99999994f,1.f,nan})
        {
            volatile long double ratio=.8f*(long double)maximum;
            ++checks;failures+=actual::follows(previous,maximum)!=(previous>ratio);
            volatile long double oneMinus=1.0L-turn,first=oneMinus*previous,second=(long double)turn*maximum;
            volatile long double radius=first+second;
            const Vec3 anchor{.37f,1.17f,-.13f},direction{.13f,-.37f,1.17f};
            volatile long double x=(long double)direction.x*radius;
            volatile float saved=(float)radius;
            volatile long double y=(long double)direction.y*radius,z=radius*direction.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile float ex=(float)(x+anchor.x),ey=(float)(y+anchor.y),ez=(float)(z+anchor.z);
            const auto value=actual::eye(anchor,direction,maximum,previous,turn);
            equal(value.radius,saved,"081E4431 radius store");
            equal(value.position.x,ex,"081E446A eye X");equal(value.position.y,ey,"081E4474 eye Y");equal(value.position.z,ez,"081E4479 eye Z");
        }
        for(long double height:{-1e30L,-.8L,0.0L,1.000000000000001L,std::numeric_limits<long double>::quiet_NaN()})
          for(float eye:{-.37f,0.f,1.17f,nan})
        {
            volatile long double candidate=height+.8f;
            volatile float expected=(float)(eye>candidate?(long double)eye:candidate);
            equal(actual::ground(bf2x87::wide(height),.8f,eye),expected,"081E44B1/081E44C1 unordered ground selection");
        }
    }
}
void windowEffects()
{
    namespace actual=window_effect_arithmetic;
    const Vec3 values[]={{0,0,0},{1,0,0},{0,1,0},{.13f,.37f,1.17f},{0x1p-149f,0,0},
        {1e30f,-1e30f,.13f},{std::numeric_limits<float>::quiet_NaN(),0,1}};
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(const Vec3& a:values)for(const Vec3& b:values)for(const Vec3& c:values)
        {
            // 08174684..08174743: scratch edge stores do not feed the cross.
            volatile long double bx=(long double)b.x-a.x,by=(long double)b.y-a.y,bz=(long double)b.z-a.z;
            volatile long double cx=(long double)c.x-a.x,cy=(long double)c.y-a.y,cz=(long double)c.z-a.z;
            volatile float scratch=(float)bx;scratch=(float)by;scratch=(float)bz;
            scratch=(float)cx;scratch=(float)cy;scratch=(float)cz;
            volatile long double p=by*cz,q=bz*cy,x=p-q;
            p=bz*cx;q=cz*bx;volatile long double y=p-q;
            p=bx*cy;q=by*cx;volatile long double z=p-q;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,square=yy+xx;square=zz+square;
            const Vec3 expected=deathNormal({sx,sy,sz},square),normal=actual::normal(a,b,c);
            equal(normal.x,expected.x,"08174723/08174A2B window normal X");
            equal(normal.y,expected.y,"0817472D/08174A39 window normal Y");
            equal(normal.z,expected.z,"0817473D/08174A3C window normal Z");
        }
        for(const Vec3& centre:values)for(float scale:{0.f,.13f,1.17f,1e30f})
        {
            Mat4 matrix;for(unsigned i=0;i<16;++i){volatile long double x=(long double)(i+1)*scale;matrix.m[i]=(float)x;}
            volatile long double first=(long double)matrix.m[4]*centre.y,second=(long double)matrix.m[0]*centre.x,sum=first+second;
            first=(long double)matrix.m[8]*centre.z;sum=sum+first;volatile float x=(float)(sum+matrix.m[12]);
            first=(long double)matrix.m[5]*centre.y;second=(long double)matrix.m[1]*centre.x;sum=first+second;
            first=(long double)matrix.m[9]*centre.z;sum=first+sum;volatile float y=(float)(sum+matrix.m[13]);
            first=(long double)centre.y*matrix.m[6];second=(long double)centre.x*matrix.m[2];sum=first+second;
            first=(long double)centre.z*matrix.m[10];sum=first+sum;volatile float z=(float)(sum+matrix.m[14]);
            const Vec3 result=actual::centre(matrix,centre);
            equal(result.x,x,"08174891 window world centre X");equal(result.y,y,"08174899 window world centre Y");equal(result.z,z,"0817489F window world centre Z");
        }
        for(unsigned lane=0;lane<16;++lane)
        {
            Mat4 input;for(unsigned i=0;i<16;++i)input.m[i]=i%5==0?1.f:0.f;
            unsigned signaling=opaque(0x7f800123);std::memcpy(&input.m[lane],&signaling,4);
            std::feclearexcept(FE_ALL_EXCEPT);const Mat4 result=actual::effectCopy(input);
            const bool copied=lane==6 || lane==10 || lane==14;
            const bool invalid=std::fetestexcept(FE_INVALID)!=0;
            equalBits(bits(result.m[lane]),copied?(signaling|0x00400000):signaling,
                "081748E4..08174976 window matrix signaling-NaN bits");
            equalBits(invalid,copied,"081748E4..08174976 window matrix invalid flag");
        }
        const float widths[]={-.37f,0.f,.2f,std::nextafter(.2f,1.f),1.f,1.8f,std::nextafter(1.8f,2.f),1e30f,
            std::numeric_limits<float>::quiet_NaN()};
        const Vec3 limits{.2f,1.f,1.8f};
        for(float width:widths)for(float height:widths)
        {
            int horizontal=0,vertical=0;
            for(int i=2;i>=0;--i){const float threshold=i==2?1.8f:i==1?1.f:.2f;if(width>threshold){horizontal=i;break;}}
            for(int i=2;i>=0;--i){const float threshold=i==2?1.8f:i==1?1.f:.2f;if(height>threshold){vertical=i;break;}}
            equalBits(actual::effectIndex(width,bf2x87::wide(height),limits),horizontal*3+vertical,
                "window_effect_arithmetic::effectIndex descending size selection");
        }
    }
}
void ropeCollision()
{
    namespace actual=rope_collision_arithmetic;
    const Vec3 values[]={{0,0,0},{.13f,.37f,1.17f},{1e30f,-1e30f,.13f},
        {1,.00047348597f,.00011928794f},{std::numeric_limits<float>::quiet_NaN(),0,1}};
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(const Vec3& a:values)for(const Vec3& b:values)
        {
            volatile long double x=(long double)a.x+b.x,y=(long double)a.y+b.y,z=(long double)a.z+b.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,square=yy+xx;square=zz+square;
            const Vec3 expected=deathNormal({sx,sy,sz},square),normal=actual::normalSum(a,b);
            equal(normal.x,expected.x,"081798E3/08179A0A rope normal X");equal(normal.y,expected.y,"081798EA/08179A18 rope normal Y");equal(normal.z,expected.z,"081798F7/08179A1B rope normal Z");
            x=(long double)a.x-b.x;y=(long double)a.y-b.y;z=(long double)a.z-b.z;
            sx=(float)x;sy=(float)y;sz=(float)z;
            xx=x*x;yy=y*y;zz=z*z;square=xx+yy;square=zz+square;
            const auto live=actual::startSquared(a,b);
            ++checks;failures+=!(std::isnan(square)?bf2x87::isNaN(live):live==bf2x87::wide(square));
            xx=(long double)sx*sx;yy=(long double)sy*sy;zz=(long double)sz*sz;square=xx+yy;square=square+zz;
            const auto stored=actual::endSquared({sx,sy,sz});
            ++checks;failures+=!(std::isnan(square)?bf2x87::isNaN(stored):stored==bf2x87::wide(square));
            for(int index=0;index<=5;++index)
            {
                // 081796A6..081797B8: the live sample differences become
                // ray directions, before any reload of the saved positions.
                volatile float converted=(float)index;volatile long double time=(long double)converted/5.0L;
                Vec3 first,second,forward,backward;actual::samples(a,b,b,a,index,first,second,forward,backward);
                const float av[]={a.x,a.y,a.z},bv[]={b.x,b.y,b.z};
                for(unsigned lane=0;lane<3;++lane)
                {
                    volatile long double da=(long double)bv[lane]*time,db=(long double)av[lane]*time;
                    volatile float ca=(float)da,cb=(float)db;
                    volatile long double pa=da+av[lane],pb=db+bv[lane];
                    volatile float sa=(float)pa,sb=(float)pb,f=(float)(pb-pa),r=(float)(pa-pb);
                    const float af[]={first.x,first.y,first.z},as[]={second.x,second.y,second.z};
                    const float ff[]={forward.x,forward.y,forward.z},rr[]={backward.x,backward.y,backward.z};
                    equal(af[lane],sa,"08179701 rope first sample");equal(as[lane],sb,"08179773 rope second sample");
                    equal(ff[lane],f,"08179789 rope forward direction");equal(rr[lane],r,"081797B8 rope backward direction");
                }
            }
        }
    }
}
void spawnerDisplacement()
{
    namespace actual=spawner_displacement_arithmetic;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{.13f,.37f,1.17f},{1e30f,-1e30f,.13f},
        {0x1p-149f,0,0},{1,.00047348597f,.00011928794f},{nan,0,1}};
    for(int rounding:{FE_TONEAREST})
    {
        std::fesetround(rounding);
        for(const Vec3& origin:values)for(const Vec3& position:values)
        {
            // 081907E8..08190830: live differences and squares, followed
            // by a float root store before its unordered test.
            volatile long double x=(long double)position.x-origin.x,y=(long double)position.y-origin.y,z=(long double)position.z-origin.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,square=yy+xx;square=zz+square;
            volatile float distance=(float)root(square);
            if(std::isnan(distance)){volatile float argument=(float)square;distance=std::sqrt(argument);}
            const auto d=actual::displacement(origin,position);
            equal(d.delta.x,sx,"081907F6 spawner delta X");equal(d.delta.y,sy,"081907FD spawner delta Y");equal(d.delta.z,sz,"08190804 spawner delta Z");
            equal(d.distance,distance,"08190813 spawner stored distance");
            xx=(long double)sx*sx;zz=(long double)sz*sz;square=xx+0.0L;square=zz+square;
            const Vec3 expected=deathNormal({sx,0,sz},square),direction=actual::horizontal(d.delta);
            if(bits(direction.x)!=bits(expected.x) && !(std::isnan(direction.x)&&std::isnan(expected.x)))
                std::fprintf(stderr,"spawner horizontal mode=%d origin={%a,%a,%a} position={%a,%a,%a} norm=%La\n",
                    rounding,origin.x,origin.y,origin.z,position.x,position.y,position.z,(long double)square);
            equal(direction.x,expected.x,"08190E54 horizontal X");equal(direction.y,expected.y,"08190E62 horizontal Y");equal(direction.z,expected.z,"08190E65 horizontal Z");
            const Vec3 flat=actual::flatDifference(position,origin);
            equal(flat.x,sx,"0819099B flat X");equal(flat.y,0,"0819099E flat Y");equal(flat.z,sz,"08190992 flat Z");
            for(float radius:{0.f,.13f,1.17f,1e30f})
            {
                volatile long double limit=(long double)radius+.5f;volatile float bound=(float)limit;
                xx=(long double)position.x*position.x;yy=(long double)position.y*position.y;zz=(long double)position.z*position.z;
                square=xx+yy;square=square+zz;long double length=root(square);
                if(std::isnan(length)){volatile float argument=(float)square;length=std::sqrt(argument);}
                volatile float budget=(float)((long double)bound-length);
                square=yy+xx;square=zz+square;
                const Vec3 normal=deathNormal(position,square);const auto step=actual::step(position,radius);
                equal(step.budget,budget,"08190A08 spawner step budget");
                equal(step.direction.x,normal.x,"08190DDB step direction X");equal(step.direction.y,normal.y,"08190DE9 step direction Y");equal(step.direction.z,normal.z,"08190DEC step direction Z");
                volatile long double scale=(long double)radius-distance;
                volatile long double px=scale*expected.x,py=(long double)expected.y*scale,pz=(long double)expected.z*scale;
                volatile float cx=(float)px,cy=(float)py,cz=(float)pz;
                volatile float ex=(float)(px+origin.x),ey=(float)(py+origin.y),ez=(float)(pz+origin.z);
                const Vec3 pushed=actual::pushed(origin,direction,radius,d.distance);
                equal(pushed.x,ex,"08190907 spawner push X");equal(pushed.y,ey,"0819090C spawner push Y");equal(pushed.z,ez,"0819090F spawner push Z");
            }
        }
        for(const Vec3& direction:values)for(int tries:{-3,0,1,3,16,16777217,2147483647})for(int attempt:{1,3,17})
        {
            volatile float count=(float)tries,index=(float)attempt;
            volatile long double ratio=(long double)1.17f/count,scale=ratio*index;
            volatile long double px=(long double)direction.x*scale,py=(long double)direction.y*scale,pz=scale*direction.z;
            volatile float cx=(float)px,cy=(float)py,cz=(float)pz;
            volatile float ey=(float)(py+.37f),ex=(float)(px+.13f),ez=(float)(pz+1.17f);
            const Vec3 position=actual::stepPosition(direction,{.13f,.37f,1.17f},1.17f,tries,attempt);
            equal(position.x,ex,"08190B36 spawner sampled step X");equal(position.y,ey,"08190B2E spawner sampled step Y");equal(position.z,ez,"08190B3C spawner sampled step Z");
        }
        for(const Vec3& start:values)for(const Vec3& now:values)
        {
            volatile long double dx=(long double)start.x-now.x;volatile float saved=(float)dx;
            volatile long double dy=(long double)start.y-now.y,dz=(long double)start.z-now.z;
            const bool expected=std::fabs(saved)<=0x1p-23f && std::fabs(dy)<=0x1p-23L && std::fabs(dz)<=0x1p-23L;
            ++checks;failures+=actual::unmoved(start,now)!=expected;
        }
        const Vec3 zero{0,0,0};
        for(unsigned lane=0;lane<3;++lane)
        {
            Vec3 start=zero,now=zero;
            if(lane==0){start.x=0x1p-23f;now.x=-0x1p-86f;}
            if(lane==1){start.y=0x1p-23f;now.y=-0x1p-86f;}
            if(lane==2){start.z=0x1p-23f;now.z=-0x1p-86f;}
            volatile long double dx=(long double)start.x-now.x;volatile float saved=(float)dx;
            volatile long double dy=(long double)start.y-now.y,dz=(long double)start.z-now.z;
            ++checks;failures+=actual::unmoved(start,now)!=(std::fabs(saved)<=0x1p-23f && std::fabs(dy)<=0x1p-23L && std::fabs(dz)<=0x1p-23L);
        }
    }
}
void ziplineAnimation()
{
    namespace actual=zipline_collision_arithmetic;
    unsigned rootDifferences=0,missingOverflowFlags=0;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{.13f,.37f,1.17f},{1e30f,-1e30f,.13f},{0x1p-149f,0,0},{nan,0,1}};
    for(int mode:{FE_TONEAREST})
    {
        std::fesetround(mode);
        for(const Vec3& end:values)for(const Vec3& start:values)
        {
            // 081D465B..081D46D5: discard a live length before reloading
            // float differences for the separate normalized direction.
            volatile long double x=(long double)end.x-start.x,y=(long double)end.y-start.y,z=(long double)end.z-start.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,square=yy+xx;square=square+zz;
            long double length=root(square);
            if(std::isnan(length)){volatile float argument=(float)square;length=std::sqrt(argument);}
            const auto distance=actual::animationDistance(end,start);
            const bool mismatch=std::isnan(length)?!bf2x87::isNaN(distance):distance!=bf2x87::wide(length);
            ++checks;failures+=mismatch;rootDifferences+=mismatch;
            xx=(long double)sx*sx;yy=(long double)sy*sy;zz=(long double)sz*sz;square=yy+xx;square=square+zz;
            const Vec3 expected=deathNormal({sx,sy,sz},square),direction=actual::animationDirection(end,start);
            equal(direction.x,expected.x,"081D4C71 animation direction X");equal(direction.y,expected.y,"081D4C7F animation direction Y");equal(direction.z,expected.z,"081D4C82 animation direction Z");
        }
        for(const Vec3& direction:values)for(const Vec3& previous:values)for(float time:{-.13f,0.f,.37f,1.17f})
        {
            volatile long double first=0.0L*direction.x,second=(long double).98000002f*direction.y,sum=first+second;
            first=0.0L*direction.z;sum=sum+first;volatile long double slope=std::fabs(sum);
            volatile long double x=(long double)direction.x*slope,y=slope*direction.y,z=(long double)direction.z*slope;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            x=x*time;y=y*time;z=z*time;sx=(float)x;sy=(float)y;sz=(float)z;
            volatile float ex=(float)(x+previous.x),ey=(float)(y+previous.y),ez=(float)(z+previous.z);
            Vec3 motion=previous;actual::advance(motion,direction,time);
            equal(motion.x,ex,"081D483C animation motion X");equal(motion.y,ey,"081D4854 animation motion Y");equal(motion.z,ez,"081D4857 animation motion Z");
        }
        for(unsigned lane=0;lane<16;++lane)
        {
            Mat4 input;for(unsigned i=0;i<16;++i)input.m[i]=i%5==0?1.f:0.f;
            const unsigned signaling=opaque(0x7f800123);std::memcpy(&input.m[lane],&signaling,4);
            std::feclearexcept(FE_ALL_EXCEPT);
            const Mat4 result=actual::animationTranslation(input,{.13f,.37f,1.17f},{1,2,3});
            const bool quiet=lane==7 || lane==11;
            ++checks;failures+=bool(std::fetestexcept(FE_INVALID))!=quiet;
            if(lane<12 || lane==15){++checks;failures+=bits(result.m[lane])!=(quiet?(signaling|0x00400000):signaling);}
            volatile long double x=(long double).13f+1,y=(long double).37f+2,z=(long double)1.17f+3;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            equal(result.m[12],sx,"081D4B09 animation translation X");equal(result.m[13],sy,"081D4B1F animation translation Y");equal(result.m[14],sz,"081D4B25 animation translation Z");
        }
        volatile float maximum=std::numeric_limits<float>::max();
        Vec3 motion{0,0,0};std::feclearexcept(FE_ALL_EXCEPT);
        actual::advance(motion,{0,maximum,0},0);
        const bool missing=!std::fetestexcept(FE_OVERFLOW);
        ++checks;failures+=missing;missingOverflowFlags+=missing;
        equal(motion.x,0,"081D47F9 scratch overflow retains live X");equal(motion.y,0,"081D4804 scratch overflow retains live Y");equal(motion.z,0,"081D480C scratch overflow retains live Z");
    }
    if(rootDifferences || missingOverflowFlags)std::fprintf(stderr,
        "zipline animation: %u live root differences at 081D48E9; %u missing float-store overflow flags at 081D4804\n",rootDifferences,missingOverflowFlags);
}
Vec3 ikNormal(const Vec3& start,const Vec3& target,bool effector,long double& length)
{
    volatile long double x=(long double)start.x-target.x,y=(long double)start.y-target.y,z=(long double)start.z-target.z;
    volatile float sx=(float)x,sy=(float)y,sz=(float)z;
    volatile long double xx=x*x,yy=y*y,zz=z*z,xy=yy+xx;
    volatile long double square=effector?zz+xy:xy+zz;
    volatile long double difference=square-1.0L;
    if(effector){volatile float saved=(float)difference;difference=saved;}
    if(0x1p-23L>std::fabs(difference))return {sx,sy,sz};
    if(0x1p-23L>std::fabs(square))return {0,0,0};
    long double denominator=root(square);
    if(std::isnan(denominator)){
        // 0834CB96 / 0834CC00 spill the live segment length as float.
        volatile float spill=(float)length;length=spill;
        volatile float argument=(float)square;denominator=std::sqrt(argument);
    }
    volatile long double inverse=1.0L/denominator;
    volatile float nx=(float)((long double)sx*inverse),ny=(float)((long double)sy*inverse),nz=(float)(inverse*(long double)sz);
    return {nx,ny,nz};
}
void skeletonProjection()
{
    namespace actual=dice::anim::ik_projection_arithmetic;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{.13f,.37f,1.17f},{1,0,0},{0x1p-25f,0,0},{1e30f,-1e30f,.13f},{nan,.3f,1}};
    for(int mode:{FE_TONEAREST})
    {
        std::fesetround(mode);
        for(const Vec3& start:values)for(const Vec3& end:values)for(const Vec3& handle:values)for(const Vec3& effector:values)
        {
            const Vec3 middle{.17f,.37f,.13f};
            volatile long double x=(long double)end.x-middle.x,y=(long double)end.y-middle.y,z=(long double)end.z-middle.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,sum=yy+xx;sum=sum+zz;
            long double length=root(sum);
            if(std::isnan(length)){volatile float argument=(float)sum;length=std::sqrt(argument);}
            const Vec3 a=ikNormal(start,handle,false,length);
            x=(long double)a.x*length;y=(long double)a.y*length;z=(long double)a.z*length;
            sx=(float)x;sy=(float)y;sz=(float)z;
            volatile float hx=(float)((long double)handle.x+x),hy=(float)(y+handle.y),hz=(float)(z+handle.z);
            const Vec3 b=ikNormal(start,effector,true,length);
            x=(long double)b.x*length;y=(long double)b.y*length;z=length*b.z;
            sx=(float)x;sy=(float)y;sz=(float)z;
            volatile float ex=(float)((long double)effector.x+x),ey=(float)((long double)effector.y+y),ez=(float)((long double)effector.z+z);
            const auto result=actual::project(start,middle,end,handle,effector);
            equal(result.handle.x,hx,"0834C3B2 projected handle X");equal(result.handle.y,hy,"0834C3BD projected handle Y");equal(result.handle.z,hz,"0834C3C2 projected handle Z");
            equal(result.effector.x,ex,"0834C484 projected effector X");equal(result.effector.y,ey,"0834C487 projected effector Y");equal(result.effector.z,ez,"0834C48C projected effector Z");
        }
        for(unsigned lane=0;lane<16;++lane)
        {
            Mat4 input;for(unsigned i=0;i<16;++i)input.m[i]=i%5==0?1.f:0.f;
            const unsigned signaling=opaque(0x7f800123);std::memcpy(&input.m[lane],&signaling,4);
            std::feclearexcept(FE_ALL_EXCEPT);const Mat4 result=actual::matrixCopy(input);
            const bool quiet=lane==4 || lane==8 || lane==12;
            const bool invalid=std::fetestexcept(FE_INVALID)!=0;
            equalBits(invalid,quiet,"0834C564..0834C5A3 IK matrix invalid flag");
            equalBits(bits(result.m[lane]),quiet?(signaling|0x00400000):signaling,
                "0834C564..0834C5A3 IK matrix signaling-NaN bits");
        }
        for(const Vec3& position:values)for(float scale:{0.f,.13f,1.17f,1e30f})
        {
            Mat4 parent,local,output;for(unsigned i=0;i<16;++i){volatile long double value=(long double)(i+1)*scale;parent.m[i]=(float)value;local.m[i]=i%5==0?1.f:0.f;output.m[i]=0;}
            local.m[12]=position.x;local.m[13]=position.y;local.m[14]=position.z;
            volatile long double a=(long double)parent.m[4]*position.y,b=(long double)parent.m[0]*position.x,sum=a+b;
            a=(long double)parent.m[8]*position.z;sum=sum+a;volatile float x=(float)(sum+parent.m[12]);
            a=(long double)parent.m[5]*position.y;b=(long double)parent.m[1]*position.x;sum=a+b;
            a=(long double)parent.m[9]*position.z;sum=a+sum;volatile float y=(float)(sum+parent.m[13]);
            a=(long double)position.y*parent.m[6];b=(long double)position.x*parent.m[2];sum=a+b;
            a=(long double)position.z*parent.m[10];sum=a+sum;volatile float z=(float)(sum+parent.m[14]);
            actual::translation(output,local,parent);
            equal(output.m[12],x,"0834C7BD/0834CA86 IK translation X");equal(output.m[13],y,"0834C7C4/0834CA89 IK translation Y");equal(output.m[14],z,"0834C7C7/0834CA8C IK translation Z");
        }
        for(bool effector:{false,true})
        {
            volatile long double inputLength=1e39L;
            volatile float expectedLength=(float)inputLength;
            bf2x87::Real length=bf2x87::wide(inputLength);std::feclearexcept(FE_ALL_EXCEPT);
            const Vec3 result=actual::normalized({0,0,0},{nan,0,0},effector,length);
            equalBits(std::fetestexcept(FE_OVERFLOW)!=0,1,"ik_projection_arithmetic::normalized retained length store overflow");
            equalBits(length==bf2x87::wide(expectedLength),1,"ik_projection_arithmetic::normalized retained length reload");
            equalBits(std::isnan(result.x),1,"ik_projection_arithmetic::normalized unordered output");
        }
    }
}
void ziplineEndpoint()
{
    namespace actual=dice::hfe::world::zipline_endpoint_arithmetic;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{.13f,.37f,1.17f},{1,0,0},{0x1p-25f,0,0},{1e30f,-1e30f,.13f},{nan,.3f,1}};
    for(int mode:{FE_TONEAREST})
    {
        std::fesetround(mode);
        for(const Vec3& start:values)for(const Vec3& target:values)for(float radius:{0.f,.13f,1.f,50.f,1e30f})
        {
            // 081D1A4C..081D1B09: x87 differences survive their float copies;
            // the signed unit difference is stored before its sign is cleared.
            volatile long double x=(long double)target.x-start.x,y=(long double)target.y-start.y,z=(long double)target.z-start.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,sum=yy+xx;sum=zz+sum;
            volatile float difference=(float)(sum-1.L);
            if(!(0x1p-23L>std::fabs((long double)difference)))
            {
                if(0x1p-23L>std::fabs((long double)sum))sx=sy=sz=0;
                else
                {
                    long double length=root(sum);
                    if(std::isnan(length)){volatile float input=(float)sum;length=std::sqrt(input);}
                    volatile long double inverse=1.L/length;
                    sx=(float)((long double)sx*inverse);sy=(float)((long double)sy*inverse);sz=(float)(inverse*sz);
                }
            }
            volatile float dx=(float)((long double)radius*sx),dy=(float)((long double)radius*sy),dz=(float)((long double)radius*sz);
            const Vec3 direction=actual::direction(start,target,radius);
            equal(direction.x,dx,"081D1B03 endpoint direction X");equal(direction.y,dy,"081D1B06 endpoint direction Y");equal(direction.z,dz,"081D1B09 endpoint direction Z");
            volatile float ex=(float)((long double)dx+start.x),ey=(float)((long double)dy+start.y),ez=(float)((long double)dz+start.z);
            const Vec3 endpoint=actual::endpoint(start,direction);
            equal(endpoint.x,ex,"081D1CA9 terrain endpoint X");equal(endpoint.y,ey,"081D1CB1 terrain endpoint Y");equal(endpoint.z,ez,"081D1CB7 terrain endpoint Z");
        }
    }
}
void ziplineObjectArguments()
{
    namespace actual=dice::hfe::world::zipline_collision_arithmetic;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{.13f,.37f,1.17f},{1,0,0},{0x1p-25f,0,0},{1e30f,-1e30f,.13f},{nan,.3f,1}};
    for(int mode:{FE_TONEAREST})
    {
        std::fesetround(mode);
        for(const Vec3& axis:values)
        {
            volatile long double xx=(long double)axis.x*axis.x,yy=(long double)axis.y*axis.y,zz=(long double)axis.z*axis.z,sum=yy+xx;sum=zz+sum;
            volatile float difference=(float)(sum-1.L);
            Vec3 expected=axis;
            if(!(0x1p-23L>std::fabs((long double)difference)))
            {
                if(0x1p-23L>std::fabs((long double)sum))expected={0,0,0};
                else
                {
                    long double length=root(sum);
                    if(std::isnan(length)){volatile float input=(float)sum;length=std::sqrt(input);}
                    volatile long double inverse=1.L/length;
                    expected={(float)((long double)axis.x*inverse),(float)((long double)axis.y*inverse),(float)(inverse*axis.z)};
                }
            }
            const Vec3 normal=actual::objectNormal(axis);
            equal(normal.x,expected.x,"081D424C object normal X");equal(normal.y,expected.y,"081D425A object normal Y");equal(normal.z,expected.z,"081D425D object normal Z");
            for(const Vec3& position:values)for(float height:{0.f,.13f,1.8f,INFINITY})
            {
                Vec3 down;
                for(unsigned lane=0;lane<3;++lane){volatile long double product=(long double)height*(lane==1?-1.L:0.L);(&down.x)[lane]=(float)product;}
                Vec3 from,direction;actual::fallback(position,normal,down,from,direction);
                for(unsigned lane=0;lane<3;++lane)
                {
                    // 081D4110..081D41C2 stores each product and origin,
                    // but the second subtraction retains the live origin.
                    volatile long double product=(long double)(&expected.x)[lane]*.1f;volatile float saved=(float)product;
                    volatile long double origin=(long double)(&position.x)[lane]-product;volatile float savedOrigin=(float)origin;
                    volatile long double delta=origin-(&position.x)[lane];saved=(float)delta;
                    volatile float expectedDirection=(float)(delta+(&down.x)[lane]);
                    equal((&from.x)[lane],savedOrigin,"081D416F..081D4183 fallback origin");
                    equal((&direction.x)[lane],expectedDirection,"081D41B4..081D41C2 fallback direction");
                }
            }
        }
        for(const Vec3& start:values)for(const Vec3& position:values)
        {
            volatile long double x=(long double)start.x-position.x,y=(long double)start.y-position.y,z=(long double)start.z-position.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double xx=x*x,yy=y*y,zz=z*z,sum=yy+xx;sum=zz+sum;
            volatile float expected=(float)root(sum);
            if(std::isnan(expected)){volatile float input=(float)sum;expected=std::sqrt(input);}
            equal(actual::objectDistance(start,position),expected,"081D4010 stored object-collision distance");
        }
        volatile float maximum=FLT_MAX;
        std::feclearexcept(FE_ALL_EXCEPT);
        actual::objectDistance({maximum,0,0},{-maximum,0,0});
        ++checks;failures+=!std::fetestexcept(FE_OVERFLOW);
    }
}
void ziplinePositionSearch()
{
    namespace actual=dice::hfe::world::zipline_motion_arithmetic;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{.13f,.37f,1.17f},{1,0,0},{0x1p-25f,0,0},{1e30f,-1e30f,.13f},{nan,.3f,1}};
    const Vec3 basis[]={{1,0,0},{-1,0,0},{0,0,1},{0,0,-1},{1,0,1},{1,0,-1},{-1,0,1},{-1,0,-1},{1,1,0},{-1,1,0},{0,1,1},{0,1,-1},{1,1,1},{1,1,-1},{-1,1,1},{-1,1,-1},{1,-1,0},{-1,-1,0},{0,-1,1},{0,-1,-1},{1,-1,1},{1,-1,-1},{-1,-1,1},{-1,-1,-1}};
    for(int mode:{FE_TONEAREST})
    {
        std::fesetround(mode);
        for(const Vec3& b:basis)for(int radius=0;radius<4;++radius)
        {
            volatile long double n=(long double)radius+1.L;
            volatile long double x=(long double)b.x*.4f,y=(long double)b.y*.4f,z=(long double).4f*b.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            x=x*n;y=y*n;z=n*z;sx=(float)x;sy=(float)y;sz=(float)z;
            const Vec3 result=actual::searchDirection(b,radius);
            equal(result.x,sx,"081CF2AF/081CF4F2 search direction X");equal(result.y,sy,"081CF2B2/081CF4F7 search direction Y");equal(result.z,sz,"081CF2B8/081CF500 search direction Z");
        }
        for(const Vec3& shelf:values)for(const Vec3& direction:values)
        {
            for(bool lift:{false,true})
            {
                volatile long double x=(long double)direction.x+shelf.x,y=(long double)direction.y+shelf.y,z=(long double)direction.z+shelf.z;
                volatile float sx=(float)x,sy=(float)y,sz=(float)z;
                if(lift)y=y+.9f;sy=(float)y;
                const Vec3 result=actual::searchPosition(shelf,direction,lift);
                equal(result.x,sx,"081CF724/081CFA70 lifted X");equal(result.y,sy,"081CF72B/081CFA77 live lifted Y");equal(result.z,sz,"081CF728/081CFA74 lifted Z");
            }
            for(const Vec3& ladder:values)
            {
                volatile long double x=(long double)direction.x+shelf.x,y=(long double)direction.y+shelf.y,z=(long double)direction.z+shelf.z;
                volatile float sx=(float)x,sy=(float)y,sz=(float)z;
                x=x-ladder.x;y=y-y;z=z-ladder.z;sx=(float)x;sy=(float)y;sz=(float)z;
                volatile long double xx=x*x,yy=y*y,zz=z*z,sum=yy+xx;sum=zz+sum;
                long double distance=root(sum);
                if(std::isnan(distance)){volatile float input=(float)sum;distance=std::sqrt(input);}
                ++checks;failures+=actual::besideLadder(shelf,direction,ladder)!=((long double).6f>distance);
            }
        }
    }
}
void ziplineUpdate()
{
    namespace actual=dice::hfe::world::zipline_update_arithmetic;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{.13f,.37f,1.17f},{1,0,0},{0x1p-25f,0,0},{1e30f,-1e30f,.13f},{nan,.3f,1}};
    for(int mode:{FE_TONEAREST})
    {
        std::fesetround(mode);
        for(const Vec3& direction:values)for(const Vec3& accumulated:values)for(float dt:{0.f,.13f,1.f,1e30f,nan})
        {
            // 081D3819..081D38DE: all three zero/vertical dot products,
            // acceleration copies, timestep copies and live integrated squares.
            volatile long double a=(long double)direction.x*0.L,b=(long double).98000002f*direction.y,c=0.L*direction.z,sum=b+a;sum=c+sum;
            volatile long double slope=std::fabs((long double)sum),x=(long double)direction.x*slope,y=slope*direction.y,z=(long double)direction.z*slope;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            x=x*dt;y=y*dt;z=z*dt;sx=(float)x;sy=(float)y;sz=(float)z;
            x=x+accumulated.x;y=y+accumulated.y;z=z+accumulated.z;sx=(float)x;sz=(float)z;sy=(float)y;
            volatile long double xx=x*x,zz=z*z,yy=y*y;sum=xx+yy;sum=sum+zz;
            long double speed=root(sum);if(std::isnan(speed)){volatile float input=(float)sum;speed=std::sqrt(input);}
            volatile float savedSpeed=(float)speed;Vec3 result=accumulated;
            const float actualSpeed=actual::integrate(result,direction,dt);
            equal(result.x,sx,"081D38A4 integrated X");equal(result.y,sy,"081D38C1 integrated Y");equal(result.z,sz,"081D38BA integrated Z");equal(actualSpeed,savedSpeed,"081D38DE speed from live integrated components");
        }
        for(const Vec3& start:values)for(const Vec3& direction:values)for(const Vec3& from:values)for(float length:{0.f,.13f,1.f,1e30f,nan})
        {
            volatile long double y=(long double)direction.y*from.y,x=(long double)direction.x*from.x,z=(long double)direction.z*from.z,along=y+x;along=along+z;
            if(along>(long double)length)along=length;
            x=(long double)direction.x*along;y=(long double)direction.y*along;z=(long double)direction.z*along;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            sx=(float)(x+start.x);sy=(float)(y+start.y);sz=(float)(z+start.z);
            const Vec3 result=actual::projected(start,direction,from,length);
            equal(result.x,sx,"081D370C projected X");equal(result.y,sy,"081D3712 projected Y");equal(result.z,sz,"081D3718 projected Z");
        }
        volatile float largeDirection=1e30f;
        Vec3 result{0,0,0};std::feclearexcept(FE_ALL_EXCEPT);
        actual::integrate(result,{largeDirection,largeDirection,0},0);
        ++checks;failures+=!std::fetestexcept(FE_OVERFLOW);
        equal(result.x,0,"081D3865 scratch overflow retains live acceleration through zero dt");
    }
}
void projectileCollision()
{
    namespace actual=dice::hfe::world::projectile_collision_arithmetic;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    {
        // Check the retained-register helper contract at 08281F26. The real
        // projectile supplies a NaN speed on this fallback, so this deliberately
        // overflowing retained operand is helper coverage, not a reachable
        // finite projectile state or a production-function mutation claim.
        volatile long double retainedInput=1e39L;
        bf2x87::Real retained=bf2x87::wide(retainedInput);
        Vec3 direction{nan,0,0};
        std::feclearexcept(FE_ALL_EXCEPT);
        projectile_frame::normalise(direction,bf2x87::wide(nan),true,&retained);
        equalBits(std::fetestexcept(FE_OVERFLOW)!=0,1,"08281F26 retained register float-store overflow");
        equalBits(std::isinf(bf2x87::store(retained)),1,"08281F26 retained register reload");
    }
    const Vec3 velocities[]={{0,0,0},{1,0,0},{.13f,-.37f,1.17f},{10,.0001f,0},{1,.00047348597f,.00011928794f},{0x1p-25f,0,0},{1e30f,-1e30f,.13f},{nan,1,2},{INFINITY,0,0}};
    const Vec3 normals[]={{0,0,0},{1,0,0},{0,1,0},{.13f,.37f,1.17f},{-.3f,.7f,-.1f},{nan,1,2},{INFINITY,0,0}};
    for(int mode:{FE_TONEAREST})
    {
        std::fesetround(mode);
        for(const Vec3& velocity:velocities)for(const Vec3& normal:normals)
        {
            // 080DCD37..080DD677: lane copies, live (Y+X)+Z norm,
            // live signed unit difference and stored normalized lanes.
            volatile long double x=velocity.x,y=velocity.y,z=velocity.z,xx=x*x,yy=y*y,zz=z*z,sum=yy+xx;sum=sum+zz;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            volatile long double difference=sum-1.L;
            if(!(0x1p-23L>std::fabs((long double)difference)))
            {
                if(0x1p-23L>std::fabs((long double)sum))sx=sy=sz=0;
                else
                {
                    long double length=root(sum);if(std::isnan(length)){volatile float input=(float)sum;length=std::sqrt(input);}
                    volatile long double inverse=1.L/length;
                    sx=(float)((long double)sx*inverse);sy=(float)((long double)sy*inverse);sz=(float)(inverse*sz);
                }
            }
            // 080DCDC8 / 080DCDDF / 080DCDF6 store each accumulated dot.
            volatile float nx=normal.x,dot=(float)((long double)normal.x*sx);
            dot=(float)((long double)normal.y*sy+dot);dot=(float)((long double)normal.z*sz+dot);
            unsigned sign=bits(dot)^0x80000000u;float incidence;std::memcpy(&incidence,&sign,4);
            sum=xx+yy;sum=sum+zz;
            long double speed=root(sum);if(std::isnan(speed)){volatile float input=(float)sum;speed=std::sqrt(input);}
            volatile long double a=(long double)velocity.x*nx,b=(long double)normal.y*velocity.y,c=(long double)normal.z*velocity.z,raw=b+a;raw=c+raw;
            const bool impact=-.5L>raw || speed>10.L;
            const auto result=actual::prepare(velocity,normal);
            equal(result.direction.x,sx,"080DD651 projectile unit X");equal(result.direction.y,sy,"080DD669 projectile unit Y");equal(result.direction.z,sz,"080DD671 projectile unit Z");
            equal(result.incidence,incidence,"080DCE00 projectile incidence sign-bit flip");
            ++checks;failures+=result.impact!=impact;
            equal(actual::detonationSpeed(velocity),(float)speed,"080DD5B4 detonation speed stored before minimum getter");
        }
        for(float angle:{-.7f,0.f,.13f,.99999994f,1.f,nan,INFINITY})for(float incidence:{-.7f,-.13f,0.f,.37f,.99999994f,nan})for(float choke:{0.f,.13f,1.f,nan})
        {
            volatile long double selected=angle>incidence?(long double)angle:(long double)incidence;
            volatile long double t=selected+.44999999f;if(t>1.L)t=1.L;
            volatile long double square=t*t,complement=1.L-square,product=complement*choke,term=1.L-product;volatile float saved=(float)term;
            equal(actual::angleTerm(angle,incidence,choke),saved,"080DD00B stored projectile angle term");
            for(float base:{.13f,.37f,1e30f,nan})for(float material:{.13f,.37f,1.17f,nan})
            {
                product=(long double)saved*base;product=(long double)material*product;
                equal(actual::damage(material,saved,base),(float)product,"080DD022 one final projectile damage store");
            }
        }
    }
}
void ropeDismount()
{
    namespace actual=dice::hfe::world::rope_dismount_arithmetic;
    const float nan=std::numeric_limits<float>::quiet_NaN();
    const Vec3 values[]={{0,0,0},{.13f,.37f,1.17f},{1,0,0},{0x1p-25f,0,0},{16777216.f,16777216.f,0},{1e30f,-1e30f,.13f},{nan,.3f,1}};
    const Vec3 basis[]={{0,0,0},{1,0,0},{-1,0,0},{0,0,1},{0,0,-1},{1,0,1},{1,0,-1},{-1,0,1},{-1,0,-1},{1,-1,0},{-1,-1,0},{0,-1,1},{0,-1,-1},{1,-1,1},{1,-1,-1},{-1,-1,1},{-1,-1,-1}};
    for(int mode:{FE_TONEAREST})
    {
        std::fesetround(mode);
        for(const Vec3& b:basis)for(float radius:{0.f,.13f,.4f,1e30f,nan})for(int index=0;index<=5;++index)
        {
            volatile long double count=(long double)index+1.L,x=(long double)b.x*radius,y=(long double)b.y*radius,z=(long double)radius*b.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            x=x*count;y=y*count;z=count*z;sx=(float)x;sy=(float)y;sz=(float)z;
            const Vec3 result=actual::direction(b,radius,index);
            equal(result.x,sx,"0817BD2C/0817BF64 dismount direction X");equal(result.y,sy,"0817BD35/0817BF6D dismount direction Y");equal(result.z,sz,"0817BD3E/0817BF76 dismount direction Z");
        }
        for(const Vec3& shelf:values)for(const Vec3& direction:values)
        {
            volatile long double x=(long double)direction.x+shelf.x,y=(long double)direction.y+shelf.y,z=(long double)direction.z+shelf.z;
            volatile float sx=(float)x,sy=(float)y,sz=(float)z;
            const Vec3 candidate=actual::candidate(shelf,direction);
            equal(candidate.x,sx,"0817C489 dismount candidate X");equal(candidate.y,sy,"0817C491 dismount candidate Y");equal(candidate.z,sz,"0817C497 dismount candidate Z");
            for(float offset:{0.f,.13f,.9f,1e30f,nan})
            {
                volatile float lifted=(float)(y+offset);const Vec3 result=actual::finish(shelf,direction,offset);
                equal(result.x,sx,"0817C34D/0817C844 dismount result X");equal(result.y,lifted,"0817C358/0817C84F dismount live lifted Y");equal(result.z,sz,"0817C34F/0817C846 dismount result Z");
            }
            for(const Vec3& start:values)
            {
                const Vec3 end{-.37f,.13f,1.17f};
                volatile long double dx=x-start.x,dy=y-start.y,dz=z-start.z;
                volatile float ax=(float)dx,ay=(float)dy,az=(float)dz;
                dx=x-end.x;dy=y-end.y;dz=z-end.z;volatile float bx=(float)dx,by=(float)dy,bz=(float)dz;
                const auto rays=actual::linkDirections(shelf,direction,start,end);
                equal(rays.start.x,ax,"0817C08B/0817C57D start ray X");equal(rays.start.y,ay,"0817C090/0817C582 start ray Y");equal(rays.start.z,az,"0817C095/0817C587 start ray Z");
                equal(rays.end.x,bx,"0817C0D1/0817C5C8 end ray X");equal(rays.end.y,by,"0817C0D7/0817C5CE end ray Y");equal(rays.end.z,bz,"0817C0DD/0817C5D4 end ray Z");
                dx=x-start.x;dy=y-y;dz=z-start.z;ax=(float)dx;ay=(float)dy;az=(float)dz;
                volatile long double xx=dx*dx,yy=dy*dy,zz=dz*dz,sum=yy+xx;sum=zz+sum;
                long double length=root(sum);if(std::isnan(length)){volatile float input=(float)sum;length=std::sqrt(input);}
                ++checks;failures+=actual::besideLadder(shelf,direction,start)!=((long double).6f>length);
            }
        }
    }
}
}
int main(int argc,char** argv)
{
    return retail_seam::runFixtureBlocks(argc,argv,"library arguments",{
#define BLOCK(name) {#name,name}
        BLOCK(artillery),BLOCK(spawn),BLOCK(collision),BLOCK(camera),BLOCK(ground),BLOCK(closeVehicleShake),BLOCK(traversalDirections),BLOCK(ziplineTerrainArguments),BLOCK(movingTarget),BLOCK(uavSamples),BLOCK(collisionProjection),BLOCK(collisionDirections),BLOCK(landCollisionArithmetic),BLOCK(objectCollisionArithmetic),BLOCK(ropePull),BLOCK(ropeAttachArithmetic),BLOCK(ropeEntryArithmetic),BLOCK(bundleLaunch),BLOCK(ladderCollision),BLOCK(deathCamera),BLOCK(windowEffects),BLOCK(ropeCollision),BLOCK(spawnerDisplacement),BLOCK(ziplineAnimation),BLOCK(skeletonProjection),BLOCK(ziplineEndpoint),BLOCK(ziplineObjectArguments),BLOCK(ziplinePositionSearch),BLOCK(ziplineUpdate),BLOCK(projectileCollision),BLOCK(ropeDismount),BLOCK(engineSway),BLOCK(engineNoise),BLOCK(lightDirection),BLOCK(ragdollAxis),BLOCK(areaDistance),BLOCK(inheritedVelocity),BLOCK(supplyDirection),BLOCK(collisionFrame),BLOCK(effectMotion),BLOCK(effectProperties),BLOCK(animationFrames),BLOCK(animationInterpolation),BLOCK(compressedAnimation)
#undef BLOCK
    },checks,failures);
}
#else
int main(){return 77;}
#endif
