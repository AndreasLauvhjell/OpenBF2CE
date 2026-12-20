// FILE symbol: Mat3.cpp; Math directory placement is [INFERRED].
#include "Mat3.h"
#include "MatrixArithmetic.h"
#include "../Platform/X87Compat.h"

// static init: ELF 0x498CA0 (__tcf_0 0x498D00, _GLOBAL__I 0x498D30): iostream Init only.
#include <iostream>

namespace dice {
namespace hfe {

// ELF 0x498870; bf2 0x83B4FE0. Both images retain the intermediate rotation values.
// BF2Audio.dll 0x1000D260.
Mat3& Mat3::setInverse(const Mat3& source)
{
    const float r00 = source.m[0];
    m[0] = r00;
    const float r10 = source.m[3];
    m[1] = r10;
    const float r01 = source.m[1];
    m[3] = r01;
    const float r11 = source.m[4];
    m[4] = r11;
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083B500A..083B5037; libaidll 004988A8..004988D6.
    using namespace bf2x87;
    // Keep FCHS before FSTP even when the compiler assumes nearest rounding.
    const auto negative=[](Real value) {
#if defined(BF2X87_NATIVE_EXTENDED)
        volatile Real result=-value;
        return Real(result);
#else
        return -value;
#endif
    };
    const Real tx=negative(add(mul(wide(r00),wide(source.m[6])),mul(wide(r01),wide(source.m[7]))));
    m[6]=store(tx);
    const Real ty=negative(add(mul(wide(r10),wide(source.m[6])),mul(wide(r11),wide(source.m[7]))));
    m[5]=m[2]=0;
    m[7]=store(ty);
#else
    m[6] = -(r00 * source.m[6] + r01 * source.m[7]);
    const float ty = -(r10 * source.m[6] + r11 * source.m[7]);
    m[5] = m[2] = 0.0f;
    m[7] = ty;
#endif
    // shipped defect: m[8] is never initialized here.
    return *this;
}

// ELF 0x4988E0; bf2 0x83B5040.
// BF2Audio.dll 0x1000D2B0.
Mat3& Mat3::mult(const Mat3& lhs, const Mat3& rhs)
{
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083B5040..083B50D4; libaidll 004988E0..00498983.
    using namespace bf2x87;
    for (int column=0;column<2;++column)
        for (int row=0;row<3;++row) {
            const Real value=add(mul(wide(rhs.m[3+column]),wide(lhs.m[row*3+1])),
                mul(wide(rhs.m[column]),wide(lhs.m[row*3])));
            m[row*3+column]=store(row==2 ? add(value,wide(rhs.m[6+column])) : value);
        }
    m[2]=m[5]=0;
    m[8]=1;
#else
    m[0] = rhs.m[0] * lhs.m[0] + rhs.m[3] * lhs.m[1];
    m[3] = rhs.m[0] * lhs.m[3] + rhs.m[3] * lhs.m[4];
    m[6] = rhs.m[0] * lhs.m[6] + rhs.m[3] * lhs.m[7] + rhs.m[6];
    m[1] = rhs.m[1] * lhs.m[0] + rhs.m[4] * lhs.m[1];
    m[4] = rhs.m[1] * lhs.m[3] + rhs.m[4] * lhs.m[4];
    m[7] = rhs.m[1] * lhs.m[6] + rhs.m[4] * lhs.m[7] + rhs.m[7];
    m[2] = m[5] = 0.0f;
    m[8] = 1.0f;
#endif
    return *this;
}

// ELF 0x498990; bf2 0x83B50E0.
// BF2Audio.dll 0x1000D340.
Mat3& Mat3::fullMult(const Mat3& lhs, const Mat3& rhs)
{
#if DEDICATED && !defined(_MSC_VER)
    for (int column = 0; column < 3; ++column)
        for (int row = 0; row < 3; ++row)
        {
            // bf2 083B50E0..083B51D9; libaidll 00498990..00498A89.
            using namespace bf2x87;
            m[row*3+column]=store(add(add(mul(wide(rhs.m[3+column]),wide(lhs.m[row*3+1])),
                mul(wide(rhs.m[column]),wide(lhs.m[row*3]))),
                mul(wide(rhs.m[6+column]),wide(lhs.m[row*3+2]))));
        }
#else
    matrixarith::full3(m, lhs.m, rhs.m, false);
#endif
    return *this;
}

// ELF 0x498A90; bf2 0x83B51E0.
// BF2Audio.dll 0x1000D430.
Mat3& Mat3::rotMult(const Mat3& lhs, const Mat3& rhs)
{
#if DEDICATED && !defined(_MSC_VER)
    // bf2 083B51E0..083B5236; libaidll 00498A90..00498AE6.
    using namespace bf2x87;
    for (int column=0;column<2;++column)
        for (int row=0;row<2;++row)
            m[row*3+column]=store(add(mul(wide(rhs.m[3+column]),wide(lhs.m[row*3+1])),
                mul(wide(rhs.m[column]),wide(lhs.m[row*3]))));
#else
    m[0] = rhs.m[0] * lhs.m[0] + rhs.m[3] * lhs.m[1];
    m[3] = rhs.m[0] * lhs.m[3] + rhs.m[3] * lhs.m[4];
    m[1] = rhs.m[1] * lhs.m[0] + rhs.m[4] * lhs.m[1];
    m[4] = rhs.m[1] * lhs.m[3] + rhs.m[4] * lhs.m[4];
#endif
    return *this;
}

// ELF 0x498AF0; bf2 0x83B5240. A full product returned by value.
// BF2Audio.dll 0x1000D480.
Mat3 Mat3::operator*(const Mat3& rhs) const
{
    Mat3 result = {};
#if DEDICATED && !defined(_MSC_VER)
    for (int row = 0; row < 3; ++row)
        for (int column = 0; column < 3; ++column)
        {
            // bf2 083B525D..083B5372; libaidll 00498B13..00498C39.
            using namespace bf2x87;
            result.m[row*3+column]=store(add(add(
                mul(wide(rhs.m[3+column]),wide(m[row*3+1])),
                mul(wide(rhs.m[column]),wide(m[row*3]))),
                mul(wide(rhs.m[6+column]),wide(m[row*3+2]))));
        }
#else
    matrixarith::full3(result.m, m, rhs.m, true);
#endif
    return result;
}

} // namespace hfe
} // namespace dice
