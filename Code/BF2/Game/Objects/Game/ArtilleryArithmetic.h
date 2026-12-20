// [INFERRED] Placement of the dedicated ELF expressions around the artillery
// range calculation's library calls.
#pragma once
#include "../../../Platform/X87Compat.h"
#include "../../../Math/Vec3.h"
#if DEDICATED && !defined(_MSC_VER)
namespace dice { namespace hfe { namespace world { namespace artillery_arithmetic {
using namespace bf2x87;
// ELF 0816D490..0816D518 (calcParabellicXDistance). The sine result enters the
// flight term, which stays wide through the discriminant (0816D4EA..0816D4FC)
// although a float copy is taken at 0816D4D2 (FSTS); only the negated half reads
// that copy (0816D4D5..0816D4E7, XORPS on the float). The returned product is
// stored with a non-popping FSTS at 0816D510 and returned live in ST0.
inline float parabolicTime(float gravity, float velocity, float height, Real sine)
{
    const Real heightTerm = div(mul(wide(height), wide(-2.0f)), wide(gravity));
    const Real flightTerm = div(mul(sine, add(wide(velocity), wide(velocity))), wide(gravity));
    const float storedFlight = store(flightTerm);
    const float negativeHalf = store(mul(wide(-storedFlight), wide(0.5f)));
    const Real half = mul(flightTerm, wide(0.5f));
    return store(add(rootFloat(sub(mul(half, half), heightTerm)), wide(negativeHalf)));
}
inline Real parabolicDistance(float gravity, float velocity, float height, Real sine, Real cosine)
{
    return mul(mul(cosine, wide(velocity)), wide(parabolicTime(gravity, velocity, height, sine)));
}
// ELF 0816D613..0816D620: absolute value precedes the float height store.
inline float heightDifference(float to, float from)
{
    return store(bf2x87::abs(sub(wide(to), wide(from))));
}
// ELF 0816D611..0816D662 (calcArtilleryAngles): both differences squared wide,
// the root wide (SQRTF only for an unordered root), stored as float.
inline float horizontalDistance(const Vec3& from, const Vec3& to)
{
    const Real x = sub(wide(to.x), wide(from.x));
    const Real z = sub(wide(to.z), wide(from.z));
    return store(rootFloat(add(mul(z, z), mul(x, x))));
}

// ELF 0816D7DF..0816D811: X*X + Z*Z, root, then the float multiplicand store.
inline float horizontalLength(float x, float z)
{
    return store(rootFloat(add(mul(wide(x), wide(x)), mul(wide(z), wide(z)))));
}

// ELF 0816D5B9..0816D608 / 0816DB90..0816DBF5 and 0816D859..0816D898:
// the near-unit difference is stored, while the magnitude remains live. Both
// unordered tests take the root path, just as JBE does after FUCOMIP.
inline void normalize(Vec3& value, Real squared)
{
    const Real epsilon = wide(1.192092896e-07f);
    if (quietGreater(epsilon, bf2x87::abs(wide(store(sub(squared, wide(1)))))))
        return;
    if (!quietGreater(epsilon, bf2x87::abs(squared)))
    {
        const Real inverse = div(wide(1), rootFloat(squared));
        value.x = store(mul(wide(value.x), inverse));
        value.y = store(mul(wide(value.y), inverse));
        value.z = store(mul(inverse, wide(value.z)));
    }
    else
        value.x = value.y = value.z = 0.0f;
}

// ELF 0816D568..0816D5B7: square the unrounded differences even though all
// three components are also stored before normalization.
inline Vec3 direction(const Vec3& from, const Vec3& to)
{
    const Real x = sub(wide(to.x), wide(from.x));
    const Real y = sub(wide(to.y), wide(from.y));
    const Real z = sub(wide(to.z), wide(from.z));
    Vec3 result{store(x), store(y), store(z)};
    normalize(result, add(add(mul(y, y), mul(x, x)), mul(z, z)));
    return result;
}

// ELF 0816D68A..0816D70B: one float argument store after the entire chain.
// The unordered root arm stores its negative half as float at 0816DB57.
inline float launchArgument(float velocity, float gravity, float distance, float height)
{
    const Real squared = mul(wide(velocity), wide(velocity));
    const Real factor = div(add(squared, squared), mul(wide(gravity), wide(distance)));
    const Real half = mul(wide(0.5f), factor);
    Real negativeHalf = mul(wide(0.5f), -factor);
    const Real inner = add(div(mul(squared, mul(wide(height), wide(-2.0f))),
                               mul(mul(wide(distance), wide(distance)), wide(gravity))), wide(1));
    const Real discriminant = sub(mul(half, half), inner);
    Real root = squareRoot(discriminant);
    if (isNaN(root))
    {
        negativeHalf = wide(store(negativeHalf));
        root = wide(::sqrtf(store(discriminant)));
    }
    return store(add(negativeHalf, root));
}

// ELF 0816D74F..0816D7B6: the root and both products remain extended.
inline Vec3 horizontalDirection(const Vec3& direction, float transformY)
{
    const Real x = wide(direction.x), y = wide(direction.y), z = wide(direction.z);
    const Real scale = rootFloat(add(div(sub(mul(y, y), mul(wide(transformY), wide(transformY))),
                                         add(mul(x, x), mul(z, z))), wide(1)));
    return {store(mul(x, scale)), transformY, store(mul(z, scale))};
}

// ELF 0816D83E..0816D8CF: (Y*Y + X*X) + Z*Z, with float stores after scaling.
inline void normalizeVertical(Vec3& value)
{
    const Real x = wide(value.x), y = wide(value.y), z = wide(value.z);
    normalize(value, add(add(mul(y, y), mul(x, x)), mul(z, z)));
}

// ELF 0816D8D2..0816D930: the numerator's zero product and sum have float
// scratch stores; the horizontal square sum, root, division and clamp are live.
inline float yawArgument(const Vec3& direction)
{
    const Real x = wide(direction.x), z = wide(direction.z);
    const float zeroProduct = store(mul(wide(0), x));
    const float numerator = store(add(wide(zeroProduct), z));
    Real cosine = div(wide(numerator), rootFloat(add(mul(x, x), mul(z, z))));
    if (quietGreater(wide(-1), cosine))
        cosine = wide(-1);
    else if (quietGreater(cosine, wide(1)))
        cosine = wide(1);
    return store(cosine);
}
} } } }
#endif
