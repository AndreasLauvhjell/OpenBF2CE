// Selective stores in the dedicated plan interpreter's inline expressions.
#ifndef BF2_AI_PLANARITHMETIC_H
#define BF2_AI_PLANARITHMETIC_H
#if DEDICATED && !defined(_MSC_VER)
#include "../../../../Math/Vec3.h"
#include "../../../../Platform/X87Compat.h"
namespace dice { namespace hfe { namespace ai { namespace plan_arithmetic {
using bf2x87::wide;
using R = bf2x87::Real;

inline R clamp(R value)
{
    if (wide(-1) > value) return wide(-1);
    return value > wide(1) ? wide(1) : value;
}

// ELF 002B998D..002B9A11 / 002B9C07..002B9C4E and 002B9FF2..002BA0A0 /
// 002BA1D1..002BA218: the unit test and root keep the
// square sum live; the zero test reads its binary32 copy. Unordered tests reach the root.
inline void lookDirection(Vec3& direction)
{
    const R sum = (wide(direction.y)*wide(direction.y) + wide(direction.x)*wide(direction.x))
                + wide(direction.z)*wide(direction.z);
    if (wide(1.1920929e-07f) > bf2x87::abs(sum-wide(1))) return;
    if (1.1920929e-07f > std::fabs(bf2x87::store(sum))) {
        direction.x=direction.y=direction.z=0;
        return;
    }
    const R inverse=wide(1)/bf2x87::rootFloat(sum);
    direction.x=bf2x87::store(wide(direction.x)*inverse);
    direction.y=bf2x87::store(wide(direction.y)*inverse);
    direction.z=bf2x87::store(inverse*wide(direction.z));
}

// ELF 002AAFDC..002AB015: square and sum live, then store the root as binary32.
inline float carSpeed(float x, float z)
{
    return bf2x87::store(bf2x87::rootFloat(wide(x) * wide(x) + wide(z) * wide(z)));
}

// ELF 002CE415..002CE452: Y-square plus X-square, then Z-square; root spills before sampling.
inline float planeSpeed(const Vec3& velocity)
{
    return bf2x87::store(bf2x87::rootFloat((wide(velocity.y) * wide(velocity.y)
        + wide(velocity.x) * wide(velocity.x)) + wide(velocity.z) * wide(velocity.z)));
}

// ELF 002B23B9..002B2439 / 002B3558..002B35E0: differences store without popping;
// length and reciprocal remain live through normalization and the distance argument.
inline float boatDirection(const Vec2& point, const Vec2& position, Vec2& direction)
{
    const R x = wide(point.x) - wide(position.x), z = wide(point.y) - wide(position.y);
    direction.x = bf2x87::store(x); direction.y = bf2x87::store(z);
    const R length = bf2x87::rootFloat(x*x + z*z);
    if (length > wide(1e-05f)) {
        const R inverse = wide(1) / length;
        direction.x = bf2x87::store(wide(direction.x) * inverse);
        direction.y = bf2x87::store(inverse * wide(direction.y));
    }
    return bf2x87::store(length);
}

// ELF 002B3EAE..002B3F55 / 002B4958..002B49FD / 002C4250..002C42F5 /
// 002C550A..002C55AF: these entries spill the root before testing and normalization.
inline float vehicleDirection(const Vec2& point, const Vec2& position, Vec2& direction, float epsilon)
{
    const R x = wide(point.x) - wide(position.x), z = wide(point.y) - wide(position.y);
    direction.x = bf2x87::store(x); direction.y = bf2x87::store(z);
    const float length = bf2x87::store(bf2x87::rootFloat(x*x + z*z));
    if (length > epsilon) {
        const R inverse = wide(1) / wide(length);
        direction.x = bf2x87::store(wide(direction.x) * inverse);
        direction.y = bf2x87::store(inverse * wide(direction.y));
    }
    return length;
}

// ELF 002B3E22..002B3E58 and all car/tank arrival and failure arms: Y/X, then Z.
inline float forwardSpeed(const Vec3& speed, const Vec3& facing)
{
    return bf2x87::store((wide(speed.y)*wide(facing.y) + wide(speed.x)*wide(facing.x))
                        + wide(speed.z)*wide(facing.z));
}

// ELF 002B4266..002B42A4 / 002B4D0E..002B4D4C / 002C456D..002C45AB /
// 002C5827..002C5865: max(0, excess) selects the excess on unordered.
inline float turnFactor(float angle, float start, float scale, float reduction)
{
    R excess = wide(std::fabs(angle)) - wide(start);
    if (wide(0) > excess) excess = wide(0);
    R scaled = excess * wide(scale);
    if (scaled > wide(1)) scaled = wide(1);
    return bf2x87::store(wide(1) - scaled * wide(reduction));
}

// ELF 002B4074..002B40C6 / 002B4B1C..002B4B6E: the second distance spills across radius.
inline float approachDistance(const Vec2& target, const Vec2& position)
{
    const R x=wide(target.x)-wide(position.x), z=wide(target.y)-wide(position.y);
    return bf2x87::store(bf2x87::rootFloat(x*x+z*z));
}

// ELF 002B40D2..002B4112 / 002B4B7A..002B4BBA: clamp the live gap before squaring.
inline float carApproach(float distance, float radius)
{
    R gap = (wide(distance)-wide(radius))-wide(.5f);
    if (!(gap > wide(0))) gap=wide(0);
    const R squared=gap*gap;
    if (!(wide(225)>squared)) return 1;
    const R scale=squared/wide(225);
    return bf2x87::store(scale>wide(.2f) ? scale : wide(.2f));
}

// ELF 002C43DC..002C4405 / 002C5696..002C56BF: squared distance spills across radius.
inline float approachSquared(const Vec2& target, const Vec2& position)
{
    const R x=wide(target.x)-wide(position.x), z=wide(target.y)-wide(position.y);
    return bf2x87::store(x*x+z*z);
}

// ELF 002C440E..002C4466 / 002C56C8..002C571A: approach factor stays live until speed store.
inline float tankSpeed(float squared, float radius, float fallOff, float turn, float maximum)
{
    const R gap=(wide(squared)-wide(radius))-wide(.5f);
    R approach=wide(1);
    if (wide(fallOff)>gap) {
        approach=gap/wide(fallOff);
        if (!(approach>wide(.35f))) approach=wide(.35f);
    }
    const R factor=wide(turn)>approach ? approach : wide(turn);
    return bf2x87::store(factor*wide(maximum));
}

// ELF 002D0F08..002D0F31: the limit spills across the turn-control callback.
inline float tankVelocityLimit(float angle,float modifier)
{
    const R limit=(wide(angle)*wide(angle))*wide(modifier);
    return bf2x87::store(limit>wide(1) ? wide(1) : limit);
}

// ELF 002D0F4F..002D0F8F: offset remains live through both multiplications.
inline float tankRotation(float angle,float turn,float maximum,float scale)
{
    R offset=(wide(std::fabs(angle))+wide(.05f))/wide(maximum);
    if (offset>wide(1)) offset=wide(1);
    return bf2x87::store((offset*wide(turn))*wide(scale));
}

// ELF 002D08F0..002D0949: sign observes the live scaled angle; later users reload its store.
inline float tankAngle(float speed,float angle,float minimum,float maximum,float& sign)
{
    const R magnitude=wide(std::fabs(speed));
    if (wide(minimum)>magnitude) angle=0;
    R ratio=magnitude/wide(maximum);
    if (ratio>wide(1)) ratio=wide(1);
    const R scaled=(ratio*ratio)*wide(angle);
    sign=scaled>wide(0) ? 1 : wide(0)>scaled ? -1 : 0;
    return bf2x87::store(scaled);
}

// ELF 002D0BC8..002D0C19: the product stores, but its magnitude is compared while live.
inline float tankTargetSpeed(float speed,float mode,float limit)
{
    const R product=wide(speed)*wide(mode);
    const float stored=bf2x87::store(product);
    if (bf2x87::abs(product)>wide(limit)) {
        const float sign=stored>0 ? 1 : 0>stored ? -1 : 0;
        return bf2x87::store(wide(sign)*wide(limit));
    }
    return stored;
}

// ELF 002D0C19..002D0D1F: signed squared response remains live through the final clamp/sign.
inline float tankThrottle(float target,float length,float reference)
{
    R response=(wide(target)-wide(length)*wide(reference))/wide(3);
    if (response>wide(1)) response=wide(1);
    const R sign=response>wide(0) ? wide(1) : wide(0)>response ? wide(-1) : wide(0);
    R result=clamp((response*response)*sign + wide(target)/wide(15));
    if (result!=wide(0) && wide(1.5f)>wide(std::fabs(length)))
        result=result>wide(0) ? wide(1) : wide(0)>result ? wide(-1) : wide(0);
    return bf2x87::store(result);
}

// ELF 002BA345..002BA367, 002BB2C5..002BB2E7, 002BD0F5..002BD117,
// 002BDFD5..002BDFF7: X publishes before the second input load, including aliases.
inline void rotated(const Vec3& input, Vec3& output, float cosine, R sine)
{
    output.x = bf2x87::store(wide(input.x) * wide(cosine) - wide(input.z) * sine);
    output.z = bf2x87::store(sine * wide(input.x) + wide(cosine) * wide(input.z));
}

// ELF 002AB091..002AB0AE / 002AB530..002AB56C: unordered angle selects zero.
inline float sign(float value)
{
    return value > 0 ? 1.0f : 0 > value ? -1.0f : 0.0f;
}

// ELF 002AB2EA..002AB30B: ordered clamps retain an unordered scaled angle.
inline float carTurn(float angle)
{
    return bf2x87::store(clamp(wide(angle) * wide(3)));
}

// ELF 002AB366..002AB39D: the selected tilt stays live until the speed-argument store.
inline float carSlope(float speed, float x, float z)
{
    const float ax = std::fabs(x), az = std::fabs(z);
    const float tilt = az > ax ? az : ax;
    if (!(tilt > 0.15f)) return speed;
    R scale = (wide(tilt) - wide(0.15f)) / wide(0.7f);
    if (scale > wide(1)) scale = wide(1);
    return bf2x87::store((wide(1) - scale * wide(0.8f)) * wide(speed));
}

// ELF 002AB3F8..002AB4DF: response and clamps stay live through the low-speed sign test.
inline float carThrottle(float speed, float length, float reference)
{
    R response = (wide(speed) - wide(length) * wide(reference)) / wide(3);
    if (response > wide(1)) response = wide(1);
    response = clamp(wide(speed) / wide(15) + response);
    if (response != wide(0) && wide(1.5f) > wide(std::fabs(length)))
        response = response > wide(0) ? wide(1) : wide(0) > response ? wide(-1) : wide(0);
    return bf2x87::store(response);
}

// ELF 002AB0D5..002AB10E: the magnitude stores before the control-map callback.
inline float carPivot(float angle, float mode)
{
    R magnitude = wide(std::fabs(angle));
    if (mode == -1.0f) magnitude = magnitude - wide(3.1415927f);
    magnitude = bf2x87::abs(magnitude * wide(3));
    if (magnitude > wide(1)) magnitude = wide(1);
    return bf2x87::store(magnitude);
}

// ELF 002CE529..002CE539: previous minimum spills across the terrain callback.
inline R planeMinimum(float previous, float y, R ground)
{
    const R altitude = wide(y) - ground;
    return wide(previous) > altitude ? altitude : wide(previous);
}

// ELF 002CE554..002CE561: only the doubled final difference narrows.
inline float planeHeightError(float clearance, R lowest)
{
    const R difference = wide(clearance) - lowest;
    return bf2x87::store(difference + difference);
}
}}}}
#endif
#endif
