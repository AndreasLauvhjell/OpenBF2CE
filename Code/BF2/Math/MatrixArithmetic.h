// [INFERRED] Shared packaging of the client images' matrix accumulation orders.
#ifndef BF2_MATH_MATRIXARITHMETIC_H
#define BF2_MATH_MATRIXARITHMETIC_H

namespace dice { namespace hfe { namespace matrixarith {

// Each sequence indexes the products in a row/column dot product, before any transpose.
// Stores remain column-major for mutating products, including when inputs alias output.
template<unsigned int Size, unsigned int Terms>
inline float dot(const float* left, const float* right, unsigned int row, unsigned int column,
                 const unsigned char (&order)[Terms])
{
    float value = left[row * Size + order[0]] * right[order[0] * Size + column];
    for (unsigned int i = 1; i < Terms; ++i)
        value = value + left[row * Size + order[i]] * right[order[i] * Size + column];
    return value;
}

#if defined(_MSC_VER) && !defined(BF2_NATIVE_X87)
// [CHOSEN, not recovered] The same sums as full4 and affine4 below, written out: unoptimised builds spend most of a product in the
// loops and tables. Same order of every product and sum, so the result is the same to the last bit. Only for an output that does
// not overlap an input: there the order of the stores matters.
inline bool overlaps(const float* out, const float* in)
{
    return out < in + 16 && in < out + 16;
}

inline void full4Apart(float* out, const float* left, const float* right)
{
    out[0] = left[0] * right[0] + left[2] * right[8] + left[1] * right[4] + left[3] * right[12];
    out[1] = left[3] * right[13] + left[1] * right[5] + left[0] * right[1] + left[2] * right[9];
    out[2] = left[3] * right[14] + left[1] * right[6] + left[0] * right[2] + left[2] * right[10];
    out[3] = left[0] * right[3] + left[3] * right[15] + left[2] * right[11] + left[1] * right[7];
    out[4] = left[5] * right[4] + left[6] * right[8] + left[7] * right[12] + left[4] * right[0];
    out[5] = left[5] * right[5] + left[4] * right[1] + left[7] * right[13] + left[6] * right[9];
    out[6] = left[5] * right[6] + left[4] * right[2] + left[7] * right[14] + left[6] * right[10];
    out[7] = left[6] * right[11] + left[5] * right[7] + left[4] * right[3] + left[7] * right[15];
    out[8] = left[11] * right[12] + left[8] * right[0] + left[10] * right[8] + left[9] * right[4];
    out[9] = left[9] * right[5] + left[8] * right[1] + left[11] * right[13] + left[10] * right[9];
    out[10] = left[9] * right[6] + left[8] * right[2] + left[11] * right[14] + left[10] * right[10];
    out[11] = left[8] * right[3] + left[9] * right[7] + left[11] * right[15] + left[10] * right[11];
    out[12] = left[14] * right[8] + left[13] * right[4] + left[15] * right[12] + left[12] * right[0];
    out[13] = left[12] * right[1] + left[15] * right[13] + left[14] * right[9] + left[13] * right[5];
    out[14] = left[12] * right[2] + left[15] * right[14] + left[14] * right[10] + left[13] * right[6];
    out[15] = left[14] * right[11] + left[15] * right[15] + left[13] * right[7] + left[12] * right[3];
}

inline void affine4Apart(float* out, const float* left, const float* right)
{
    out[0] = left[0] * right[0] + left[1] * right[4] + left[2] * right[8];
    out[1] = left[1] * right[5] + left[0] * right[1] + left[2] * right[9];
    out[2] = left[0] * right[2] + left[2] * right[10] + left[1] * right[6];
    out[4] = left[6] * right[8] + left[5] * right[4] + left[4] * right[0];
    out[5] = left[6] * right[9] + left[5] * right[5] + left[4] * right[1];
    out[6] = left[4] * right[2] + left[6] * right[10] + left[5] * right[6];
    out[8] = left[10] * right[8] + left[9] * right[4] + left[8] * right[0];
    out[9] = left[10] * right[9] + left[9] * right[5] + left[8] * right[1];
    out[10] = left[8] * right[2] + left[10] * right[10] + left[9] * right[6];
    out[12] = left[14] * right[8] + left[13] * right[4] + left[12] * right[0] + right[12];
    out[13] = left[14] * right[9] + left[13] * right[5] + left[12] * right[1] + right[13];
    out[14] = left[12] * right[2] + left[14] * right[10] + left[13] * right[6] + right[14];
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}
#endif

// BF2.exe 0x006D9620; RendDX9 0x10077A30.
inline void full4(float* out, const float* left, const float* right)
{
#if defined(_MSC_VER) && !defined(BF2_NATIVE_X87)
    if (!overlaps(out, left) && !overlaps(out, right))
    {
        full4Apart(out, left, right);
        return;
    }
#endif
    static const unsigned char order[16][4] = {
        {0,2,1,3}, {3,1,0,2}, {3,1,0,2}, {0,3,2,1},
        {1,2,3,0}, {1,0,3,2}, {1,0,3,2}, {2,1,0,3},
        {3,0,2,1}, {1,0,3,2}, {1,0,3,2}, {0,1,3,2},
        {2,1,3,0}, {0,3,2,1}, {0,3,2,1}, {2,3,1,0}
    };
    for (unsigned int column = 0; column < 4; ++column)
        for (unsigned int row = 0; row < 4; ++row)
            out[row * 4 + column] = dot<4>(left, right, row, column, order[row * 4 + column]);
}

// BF2.exe 0x006D9840 / 0x006D9CC0; RendDX9 0x10077C50 / 0x10078180.
inline void affine4(float* out, const float* left, const float* right, bool rotationOnly)
{
#if defined(_MSC_VER) && !defined(BF2_NATIVE_X87)
    if (!rotationOnly && !overlaps(out, left) && !overlaps(out, right))
    {
        affine4Apart(out, left, right);
        return;
    }
#endif
    static const unsigned char affineOrder[12][3] = {
        {0,1,2}, {1,0,2}, {0,2,1},
        {2,1,0}, {2,1,0}, {0,2,1},
        {2,1,0}, {2,1,0}, {0,2,1},
        {2,1,0}, {2,1,0}, {0,2,1}
    };
    static const unsigned char rotationZ[3][3] = {{0,1,2}, {2,1,0}, {2,1,0}};
    for (unsigned int column = 0; column < 3; ++column)
        for (unsigned int row = 0; row < (rotationOnly ? 3u : 4u); ++row)
        {
            const unsigned char* const order = rotationOnly && column == 2      // a pointer: MSVC 17.5 takes no reference to an array here
                ? rotationZ[row] : affineOrder[row * 3 + column];
            // Translation is added before the final store, as in the x87 listing.
            float value = left[row * 4 + order[0]] * right[order[0] * 4 + column];
            for (unsigned int i = 1; i < 3; ++i)
                value = value + left[row * 4 + order[i]] * right[order[i] * 4 + column];
            if (row == 3)
                value = value + right[12 + column];
            out[row * 4 + column] = value;
        }
    if (!rotationOnly)
    {
        out[3] = out[7] = out[11] = 0.0f;
        out[15] = 1.0f;
    }
}

// RendDX9 0x10078F70: the by-value product is transposed; every input precedes output.
inline void returned4(float* out, const float* left, const float* right)
{
    static const unsigned char order[16][4] = {
        {2,0,1,3}, {2,0,1,3}, {2,0,1,3}, {2,1,3,0},
        {3,2,1,0}, {3,2,1,0}, {3,2,1,0}, {2,0,3,1},
        {1,3,2,0}, {1,3,2,0}, {1,3,2,0}, {1,3,2,0},
        {3,2,1,0}, {3,2,1,0}, {3,2,1,0}, {2,0,1,3}
    };
    float result[16];
    for (int column = 3; column >= 0; --column)
        for (unsigned int row = 0; row < 4; ++row)
            result[column * 4 + row] = dot<4>(left, right, row, column, order[row * 4 + column]);
    for (unsigned int i = 0; i < 16; ++i)
        out[i] = result[i];
}

// RendDX9 0x1007C180 (mutating) and 0x1007C2C0 / BF2.exe 0x006DD900 (by value).
inline void full3(float* out, const float* left, const float* right, bool byValue)
{
    static const unsigned char mutating[9][3] = {
        {0,1,2}, {1,2,0}, {0,1,2}, {1,0,2}, {2,1,0}, {2,1,0}, {1,0,2}, {2,1,0}, {2,1,0}
    };
    static const unsigned char returned[9][3] = {
        {0,2,1}, {2,1,0}, {0,2,1}, {2,1,0}, {2,1,0}, {2,1,0}, {1,2,0}, {1,0,2}, {1,2,0}
    };
    if (byValue)
    {
        for (int row = 2; row >= 0; --row)
            for (unsigned int column = 0; column < 3; ++column)
                out[row * 3 + column] = dot<3>(left, right, row, column, returned[row * 3 + column]);
    }
    else
    {
        for (unsigned int column = 0; column < 3; ++column)
            for (unsigned int row = 0; row < 3; ++row)
                out[row * 3 + column] = dot<3>(left, right, row, column, mutating[row * 3 + column]);
    }
}

}}} // namespace dice::hfe::matrixarith
#endif
