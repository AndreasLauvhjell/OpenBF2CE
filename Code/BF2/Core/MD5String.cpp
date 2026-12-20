/* Copyright (C) 1991, RSA Data Security, Inc. All rights reserved.

   License to copy and use this software is granted provided that it
   is identified as the "RSA Data Security, Inc. MD5 Message-Digest
   Algorithm" in all material mentioning or referencing this software
   or this function.

   License is also granted to make and use derivative works provided
   that such works are identified as "derived from the RSA Data
   Security, Inc. MD5 Message-Digest Algorithm" in all material
   mentioning or referencing the derived work.

   RSA Data Security, Inc. makes no representations concerning either
   the merchantability of this software or the suitability of this
   software for any particular purpose. It is provided "as is"
   without express or implied warranty of any kind.

   These notices must be retained in any copies of any part of this
   documentation and/or software.
 */

// Derived from the RSA Data Security, Inc. MD5 Message-Digest Algorithm;
// this engine copy follows the MD5String.cpp instructions, independently of GameSpy's copy.
#include "MD5String.h"

#include <cstring>

namespace dice { namespace hfe {

// ELF 0x083C4F20 / 0x083C4FB0: initialization is inlined, followed by the engine helpers.
MD5String::MD5String(const char* text)
{
    MD5_CTX context;
    context.count[0] = context.count[1] = 0;
    context.state[0] = 0x67452301;
    context.state[1] = 0xefcdab89;
    context.state[2] = 0x98badcfe;
    context.state[3] = 0x10325476;
    MD5Update(&context, reinterpret_cast<const unsigned char*>(text),
              static_cast<unsigned int>(std::strlen(text)));
    MD5Final(m_digest, &context);
}

// ELF 0x083C5040 / 0x083C5070.
MD5String::MD5String()
{
    std::memset(m_digest, 0, sizeof(m_digest));
}

// ELF 0x083C50A0 / 0x083C50B0: no work.
MD5String::~MD5String() {}

// ELF 0x083C50C0.
MD5String& MD5String::operator=(const MD5String& other)
{
    if (this != &other)
        std::memcpy(m_digest, other.m_digest, sizeof(m_digest));
    return *this;
}

// ELF 0x083C50F0.
bool MD5String::operator==(const MD5String& other)
{
    for (int i = 0; i < 16; ++i)
        if (m_digest[i] != other.m_digest[i])
            return false;
    return true;
}

// ELF 0x083C5120.
bool MD5String::operator<(const MD5String& other)
{
    for (int i = 0; i < 16; ++i)
        if (m_digest[i] < other.m_digest[i])
            return true;
    return false;
}

// ELF 0x083C5150.
bool MD5String::operator>(const MD5String& other)
{
    for (int i = 0; i < 16; ++i)
        if (m_digest[i] > other.m_digest[i])
            return true;
    return false;
}

// ELF 0x083C5180.
bool MD5String::operator<=(const MD5String& other)
{
    return *this < other || *this == other;
}

// ELF 0x083C51E0.
bool MD5String::operator>=(const MD5String& other)
{
    return *this > other || *this == other;
}

// ELF 0x083C5240: count carry precedes block processing, then copy the remainder.
void MD5Update(MD5_CTX* context, const unsigned char* input, unsigned int length)
{
    unsigned int index = (context->count[0] >> 3) & 0x3f;
    if ((context->count[0] += length << 3) < (length << 3))
        ++context->count[1];
    context->count[1] += length >> 29;

    const unsigned int partLength = 64 - index;
    unsigned int i = 0;
    if (length >= partLength)
    {
        std::memcpy(context->buffer + index, input, partLength);
        MD5Transform(context->state, context->buffer);
        for (i = partLength; i + 63 < length; i += 64)
            MD5Transform(context->state, input + i);
        index = 0;
    }
    std::memcpy(context->buffer + index, input + i, length - i);
}

// ELF .data 0x0898BF60, private to MD5String.cpp.
static unsigned char PADDING[64] = {0x80};

// ELF 0x083C5330: encode the original count, pad, append that count, emit state.
// The final encode at 0x083C53B7 is followed directly by the epilogue: no context wipe.
void MD5Final(unsigned char* digest, MD5_CTX* context)
{
    unsigned char bits[8];
    MD5Encode(bits, context->count, 8);
    const unsigned int index = (context->count[0] >> 3) & 0x3f;
    const unsigned int paddingLength = index < 56 ? 56 - index : 120 - index;
    MD5Update(context, PADDING, paddingLength);
    MD5Update(context, bits, 8);
    MD5Encode(digest, context->state, 16);
}

// ELF 0x083C5B30: little-endian words, four output bytes per iteration.
void MD5Encode(unsigned char* output, unsigned int* input, unsigned int length)
{
    for (unsigned int i = 0, j = 0; j < length; ++i, j += 4)
    {
        output[j] = static_cast<unsigned char>(input[i]);
        output[j + 1] = static_cast<unsigned char>(input[i] >> 8);
        output[j + 2] = static_cast<unsigned char>(input[i] >> 16);
        output[j + 3] = static_cast<unsigned char>(input[i] >> 24);
    }
}

// ELF 0x083C5B90: unsigned byte loads combined at shifts 0, 8, 16 and 24.
void MD5Decode(unsigned int* output, const unsigned char* input, unsigned int length)
{
    for (unsigned int i = 0, j = 0; j < length; ++i, j += 4)
        output[i] = static_cast<unsigned int>(input[j]) |
                    (static_cast<unsigned int>(input[j + 1]) << 8) |
                    (static_cast<unsigned int>(input[j + 2]) << 16) |
                    (static_cast<unsigned int>(input[j + 3]) << 24);
}

#define BF2_MD5_F(x, y, z) (((x) & (y)) | ((~x) & (z)))
#define BF2_MD5_G(x, y, z) (((x) & (z)) | ((y) & (~z)))
#define BF2_MD5_H(x, y, z) ((x) ^ (y) ^ (z))
#define BF2_MD5_I(x, y, z) ((y) ^ ((x) | (~z)))

/* BF2_MD5_ROTATE_LEFT rotates x left n bits.
 */
#define BF2_MD5_ROTATE_LEFT(x, n) (((x) << (n)) | ((x) >> (32-(n))))

/* BF2_MD5_FF, BF2_MD5_GG, BF2_MD5_HH, and BF2_MD5_II transformations for rounds 1, 2, 3, and 4.
   Rotation is separate from addition to prevent recomputation.
 */
#define BF2_MD5_FF(a, b, c, d, x, s, ac) { \
    (a) += BF2_MD5_F ((b), (c), (d)) + (x) + static_cast<unsigned int>(ac); \
    (a) = BF2_MD5_ROTATE_LEFT ((a), (s)); \
    (a) += (b); \
  }
#define BF2_MD5_GG(a, b, c, d, x, s, ac) { \
    (a) += BF2_MD5_G ((b), (c), (d)) + (x) + static_cast<unsigned int>(ac); \
    (a) = BF2_MD5_ROTATE_LEFT ((a), (s)); \
    (a) += (b); \
  }
#define BF2_MD5_HH(a, b, c, d, x, s, ac) { \
    (a) += BF2_MD5_H ((b), (c), (d)) + (x) + static_cast<unsigned int>(ac); \
    (a) = BF2_MD5_ROTATE_LEFT ((a), (s)); \
    (a) += (b); \
  }
#define BF2_MD5_II(a, b, c, d, x, s, ac) { \
    (a) += BF2_MD5_I ((b), (c), (d)) + (x) + static_cast<unsigned int>(ac); \
    (a) = BF2_MD5_ROTATE_LEFT ((a), (s)); \
    (a) += (b); \
  }

// ELF 0x083C53D0..0x083C5B25: four rounds, then add the state; no scratch wipe.
// BF2.exe 0x0065FAD0; bf2_w32ded.exe 0x0061A030.
void MD5Transform(unsigned int* state, const unsigned char* block)
{
  unsigned int a = state[0], b = state[1], c = state[2], d = state[3], x[16];

  MD5Decode(x, block, 64);

  /* Round 1 */
  BF2_MD5_FF ( a, b, c, d, x[ 0], 7, 0xd76aa478); /* 1 */
  BF2_MD5_FF ( d, a, b, c, x[ 1], 12, 0xe8c7b756); /* 2 */
  BF2_MD5_FF ( c, d, a, b, x[ 2], 17, 0x242070db); /* 3 */
  BF2_MD5_FF ( b, c, d, a, x[ 3], 22, 0xc1bdceee); /* 4 */
  BF2_MD5_FF ( a, b, c, d, x[ 4], 7, 0xf57c0faf); /* 5 */
  BF2_MD5_FF ( d, a, b, c, x[ 5], 12, 0x4787c62a); /* 6 */
  BF2_MD5_FF ( c, d, a, b, x[ 6], 17, 0xa8304613); /* 7 */
  BF2_MD5_FF ( b, c, d, a, x[ 7], 22, 0xfd469501); /* 8 */
  BF2_MD5_FF ( a, b, c, d, x[ 8], 7, 0x698098d8); /* 9 */
  BF2_MD5_FF ( d, a, b, c, x[ 9], 12, 0x8b44f7af); /* 10 */
  BF2_MD5_FF ( c, d, a, b, x[10], 17, 0xffff5bb1); /* 11 */
  BF2_MD5_FF ( b, c, d, a, x[11], 22, 0x895cd7be); /* 12 */
  BF2_MD5_FF ( a, b, c, d, x[12], 7, 0x6b901122); /* 13 */
  BF2_MD5_FF ( d, a, b, c, x[13], 12, 0xfd987193); /* 14 */
  BF2_MD5_FF ( c, d, a, b, x[14], 17, 0xa679438e); /* 15 */
  BF2_MD5_FF ( b, c, d, a, x[15], 22, 0x49b40821); /* 16 */

  /* Round 2 */
  BF2_MD5_GG ( a, b, c, d, x[ 1], 5, 0xf61e2562); /* 17 */
  BF2_MD5_GG ( d, a, b, c, x[ 6], 9, 0xc040b340); /* 18 */
  BF2_MD5_GG ( c, d, a, b, x[11], 14, 0x265e5a51); /* 19 */
  BF2_MD5_GG ( b, c, d, a, x[ 0], 20, 0xe9b6c7aa); /* 20 */
  BF2_MD5_GG ( a, b, c, d, x[ 5], 5, 0xd62f105d); /* 21 */
  BF2_MD5_GG ( d, a, b, c, x[10], 9,  0x2441453); /* 22 */
  BF2_MD5_GG ( c, d, a, b, x[15], 14, 0xd8a1e681); /* 23 */
  BF2_MD5_GG ( b, c, d, a, x[ 4], 20, 0xe7d3fbc8); /* 24 */
  BF2_MD5_GG ( a, b, c, d, x[ 9], 5, 0x21e1cde6); /* 25 */
  BF2_MD5_GG ( d, a, b, c, x[14], 9, 0xc33707d6); /* 26 */
  BF2_MD5_GG ( c, d, a, b, x[ 3], 14, 0xf4d50d87); /* 27 */
  BF2_MD5_GG ( b, c, d, a, x[ 8], 20, 0x455a14ed); /* 28 */
  BF2_MD5_GG ( a, b, c, d, x[13], 5, 0xa9e3e905); /* 29 */
  BF2_MD5_GG ( d, a, b, c, x[ 2], 9, 0xfcefa3f8); /* 30 */
  BF2_MD5_GG ( c, d, a, b, x[ 7], 14, 0x676f02d9); /* 31 */
  BF2_MD5_GG ( b, c, d, a, x[12], 20, 0x8d2a4c8a); /* 32 */

  /* Round 3 */
  BF2_MD5_HH ( a, b, c, d, x[ 5], 4, 0xfffa3942); /* 33 */
  BF2_MD5_HH ( d, a, b, c, x[ 8], 11, 0x8771f681); /* 34 */
  BF2_MD5_HH ( c, d, a, b, x[11], 16, 0x6d9d6122); /* 35 */
  BF2_MD5_HH ( b, c, d, a, x[14], 23, 0xfde5380c); /* 36 */
  BF2_MD5_HH ( a, b, c, d, x[ 1], 4, 0xa4beea44); /* 37 */
  BF2_MD5_HH ( d, a, b, c, x[ 4], 11, 0x4bdecfa9); /* 38 */
  BF2_MD5_HH ( c, d, a, b, x[ 7], 16, 0xf6bb4b60); /* 39 */
  BF2_MD5_HH ( b, c, d, a, x[10], 23, 0xbebfbc70); /* 40 */
  BF2_MD5_HH ( a, b, c, d, x[13], 4, 0x289b7ec6); /* 41 */
  BF2_MD5_HH ( d, a, b, c, x[ 0], 11, 0xeaa127fa); /* 42 */
  BF2_MD5_HH ( c, d, a, b, x[ 3], 16, 0xd4ef3085); /* 43 */
  BF2_MD5_HH ( b, c, d, a, x[ 6], 23,  0x4881d05); /* 44 */
  BF2_MD5_HH ( a, b, c, d, x[ 9], 4, 0xd9d4d039); /* 45 */
  BF2_MD5_HH ( d, a, b, c, x[12], 11, 0xe6db99e5); /* 46 */
  BF2_MD5_HH ( c, d, a, b, x[15], 16, 0x1fa27cf8); /* 47 */
  BF2_MD5_HH ( b, c, d, a, x[ 2], 23, 0xc4ac5665); /* 48 */

  /* Round 4 */
  BF2_MD5_II ( a, b, c, d, x[ 0], 6, 0xf4292244); /* 49 */
  BF2_MD5_II ( d, a, b, c, x[ 7], 10, 0x432aff97); /* 50 */
  BF2_MD5_II ( c, d, a, b, x[14], 15, 0xab9423a7); /* 51 */
  BF2_MD5_II ( b, c, d, a, x[ 5], 21, 0xfc93a039); /* 52 */
  BF2_MD5_II ( a, b, c, d, x[12], 6, 0x655b59c3); /* 53 */
  BF2_MD5_II ( d, a, b, c, x[ 3], 10, 0x8f0ccc92); /* 54 */
  BF2_MD5_II ( c, d, a, b, x[10], 15, 0xffeff47d); /* 55 */
  BF2_MD5_II ( b, c, d, a, x[ 1], 21, 0x85845dd1); /* 56 */
  BF2_MD5_II ( a, b, c, d, x[ 8], 6, 0x6fa87e4f); /* 57 */
  BF2_MD5_II ( d, a, b, c, x[15], 10, 0xfe2ce6e0); /* 58 */
  BF2_MD5_II ( c, d, a, b, x[ 6], 15, 0xa3014314); /* 59 */
  BF2_MD5_II ( b, c, d, a, x[13], 21, 0x4e0811a1); /* 60 */
  BF2_MD5_II ( a, b, c, d, x[ 4], 6, 0xf7537e82); /* 61 */
  BF2_MD5_II ( d, a, b, c, x[11], 10, 0xbd3af235); /* 62 */
  BF2_MD5_II ( c, d, a, b, x[ 2], 15, 0x2ad7d2bb); /* 63 */
  BF2_MD5_II ( b, c, d, a, x[ 9], 21, 0xeb86d391); /* 64 */

  state[0] += a;
  state[1] += b;
  state[2] += c;
  state[3] += d;

}

#undef BF2_MD5_ROTATE_LEFT
#undef BF2_MD5_FF
#undef BF2_MD5_GG
#undef BF2_MD5_HH
#undef BF2_MD5_II
#undef BF2_MD5_F
#undef BF2_MD5_G
#undef BF2_MD5_H
#undef BF2_MD5_I

} }
