// [CHOSEN, not recovered] Reads the block formats that Direct3D 9 does not have: BC4, BC5, BC6H and BC7 (BlockFormats.h). Used where a picture has to be read on the processor:
// smaller mips, screenshots, a copy into another format. The graphics card reads the textures itself.
// Written from the format description of Direct3D 11 ("BC6H Format", "BC7 Format"). Every mode was checked on the test bench, with Direct3D 11 and 12.
#pragma once
#include <cstdint>
#include <cstring>

namespace bf2blocks {

struct Texel { float v[4]; };                               // red, green, blue, alpha as a shader reads them

namespace detail {

class Bits {
public:
    explicit Bits(const unsigned char* p) { std::memcpy(word_, p, 16); }
    unsigned take(unsigned n)                               // up to 16
    {
        const unsigned at = at_ & 63, w = at_ >> 6;
        std::uint64_t v = w < 2 ? word_[w] >> at : 0;
        if (at + n > 64 && w == 0) v |= word_[1] << (64 - at);
        at_ += n;
        return static_cast<unsigned>(v & ((1u << n) - 1));
    }
private:
    std::uint64_t word_[2];                                 // little endian, as all targets
    unsigned at_ = 0;
};

// Which of two or three groups a texel belongs to, and the texel of the second and third group whose index has one bit less.
static const std::uint16_t kTwo[64] = {
    0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000,
    0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c,
    0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660,
    0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6, 0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22
};
static const std::uint8_t kTwoFixed[64] = {
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2,
    15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6, 6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15
};
static const std::uint32_t kThree[64] = {
    0xaa685050, 0x6a5a5040, 0x5a5a4200, 0x5450a0a8, 0xa5a50000, 0xa0a05050, 0x5555a0a0, 0x5a5a5050,
    0xaa550000, 0xaa555500, 0xaaaa5500, 0x90909090, 0x94949494, 0xa4a4a4a4, 0xa9a59450, 0x2a0a4250,
    0xa5945040, 0x0a425054, 0xa5a5a500, 0x55a0a0a0, 0xa8a85454, 0x6a6a4040, 0xa4a45000, 0x1a1a0500,
    0x0050a4a4, 0xaaa59090, 0x14696914, 0x69691400, 0xa08585a0, 0xaa821414, 0x50a4a450, 0x6a5a0200,
    0xa9a58000, 0x5090a0a8, 0xa8a09050, 0x24242424, 0x00aa5500, 0x24924924, 0x24499224, 0x50a50a50,
    0x500aa550, 0xaaaa4444, 0x66660000, 0xa5a0a5a0, 0x50a050a0, 0x69286928, 0x44aaaa44, 0x66666600,
    0xaa444444, 0x54a854a8, 0x95809580, 0x96969600, 0xa85454a8, 0x80959580, 0xaa141414, 0x96960000,
    0xaaaa1414, 0xa05050a0, 0xa0a5a5a0, 0x96000000, 0x40804080, 0xa9a8a9a8, 0xaaaaaa44, 0x2a4a5254
};
static const std::uint8_t kThreeFixed[2][64] = { {
    3, 3, 15, 15, 8, 3, 15, 15, 8, 8, 6, 6, 6, 5, 3, 3, 3, 3, 8, 15, 3, 3, 6, 10, 5, 8, 8, 6, 8, 5, 15, 15,
    8, 15, 3, 5, 6, 10, 8, 15, 15, 3, 15, 5, 15, 15, 15, 15, 3, 15, 5, 5, 5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3, 3
}, {
    15, 8, 8, 3, 15, 15, 3, 8, 15, 15, 15, 15, 15, 15, 15, 8, 15, 8, 15, 3, 15, 8, 15, 8, 3, 15, 6, 10, 15, 15, 10, 8,
    15, 3, 15, 10, 10, 8, 9, 10, 6, 15, 8, 15, 3, 6, 6, 8, 15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8
} };
static const std::uint8_t kShare[3][16] = {                 // of the second end colour, in 64ths, for indices of 2, 3 and 4 bits
    { 0, 21, 43, 64 }, { 0, 9, 18, 27, 37, 46, 55, 64 }, { 0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64 }
};

inline unsigned groupOf(unsigned groups, unsigned shape, unsigned texel)
{
    return groups == 1 ? 0 : groups == 2 ? (kTwo[shape] >> texel) & 1 : (kThree[shape] >> (2 * texel)) & 3;
}
inline bool shortIndex(unsigned groups, unsigned shape, unsigned texel)
{
    return texel == 0 || (groups == 2 && texel == kTwoFixed[shape]) || (groups == 3 && (texel == kThreeFixed[0][shape] || texel == kThreeFixed[1][shape]));
}

inline float halfToFloat(unsigned h)
{
    const unsigned sign = (h & 0x8000u) << 16;
    unsigned exponent = (h >> 10) & 31, rest = h & 1023;
    std::uint32_t bits;
    if (exponent == 31) bits = sign | 0x7F800000u | rest << 13;
    else if (exponent) bits = sign | (exponent + 112) << 23 | rest << 13;
    else if (!rest) bits = sign;
    else {
        exponent = 113;
        while (!(rest & 1024)) { rest <<= 1; --exponent; }
        bits = sign | exponent << 23 | (rest & 1023) << 13;
    }
    float f;
    std::memcpy(&f, &bits, 4);
    return f;
}

struct Mode6 { std::uint8_t number, relative, twoGroups, bits, step[3]; std::uint16_t field[24]; };
// field: colour | end << 2 | lowest bit << 4 | (bits - 1) << 8, in the order of the file
static const Mode6 kMode6[14] = {
    { 0, 1, 1, 10, { 5, 5, 5 }, { 0x049, 0x04a, 0x04e, 0x900, 0x901, 0x902, 0x404, 0x04d, 0x309, 0x405, 0x00e, 0x30d, 0x406, 0x01e, 0x30a, 0x408, 0x02e, 0x40c, 0x03e } },
    { 1, 1, 1, 7, { 6, 6, 6 }, { 0x059, 0x04d, 0x05d, 0x600, 0x00e, 0x01e, 0x04a, 0x601, 0x05a, 0x02e, 0x049, 0x602, 0x03e, 0x05e, 0x04e, 0x504, 0x309, 0x505, 0x30d, 0x506, 0x30a, 0x508, 0x50c } },
    { 2, 1, 1, 11, { 5, 4, 4 }, { 0x900, 0x901, 0x902, 0x404, 0x0a0, 0x309, 0x305, 0x0a1, 0x00e, 0x30d, 0x306, 0x0a2, 0x01e, 0x30a, 0x408, 0x02e, 0x40c, 0x03e } },
    { 3, 0, 0, 10, { 10, 10, 10 }, { 0x900, 0x901, 0x902, 0x904, 0x905, 0x906 } },
    { 6, 1, 1, 11, { 4, 5, 4 }, { 0x900, 0x901, 0x902, 0x304, 0x0a0, 0x04d, 0x309, 0x405, 0x0a1, 0x30d, 0x306, 0x0a2, 0x01e, 0x30a, 0x308, 0x00e, 0x02e, 0x30c, 0x049, 0x03e } },
    { 7, 1, 0, 11, { 9, 9, 9 }, { 0x900, 0x901, 0x902, 0x804, 0x0a0, 0x805, 0x0a1, 0x806, 0x0a2 } },
    { 10, 1, 1, 11, { 4, 4, 5 }, { 0x900, 0x901, 0x902, 0x304, 0x0a0, 0x04a, 0x309, 0x305, 0x0a1, 0x00e, 0x30d, 0x406, 0x0a2, 0x30a, 0x308, 0x01e, 0x02e, 0x30c, 0x04e, 0x03e } },
    { 11, 1, 0, 12, { 8, 8, 8 }, { 0x900, 0x901, 0x902, 0x704, 0x0b0, 0x0a0, 0x705, 0x0b1, 0x0a1, 0x706, 0x0b2, 0x0a2 } },
    { 14, 1, 1, 9, { 5, 5, 5 }, { 0x800, 0x04a, 0x801, 0x049, 0x802, 0x04e, 0x404, 0x04d, 0x309, 0x405, 0x00e, 0x30d, 0x406, 0x01e, 0x30a, 0x408, 0x02e, 0x40c, 0x03e } },
    { 15, 1, 0, 16, { 4, 4, 4 }, { 0x900, 0x901, 0x902, 0x304, 0x0f0, 0x0e0, 0x0d0, 0x0c0, 0x0b0, 0x0a0, 0x305, 0x0f1, 0x0e1, 0x0d1, 0x0c1, 0x0b1, 0x0a1, 0x306, 0x0f2, 0x0e2, 0x0d2, 0x0c2, 0x0b2, 0x0a2 } },
    { 18, 1, 1, 8, { 6, 5, 5 }, { 0x700, 0x04d, 0x04a, 0x701, 0x02e, 0x049, 0x702, 0x03e, 0x04e, 0x504, 0x309, 0x405, 0x00e, 0x30d, 0x406, 0x01e, 0x30a, 0x508, 0x50c } },
    { 22, 1, 1, 8, { 5, 6, 5 }, { 0x700, 0x00e, 0x04a, 0x701, 0x059, 0x049, 0x702, 0x05d, 0x04e, 0x404, 0x04d, 0x309, 0x505, 0x30d, 0x406, 0x01e, 0x30a, 0x408, 0x02e, 0x40c, 0x03e } },
    { 26, 1, 1, 8, { 5, 5, 6 }, { 0x700, 0x01e, 0x04a, 0x701, 0x05a, 0x049, 0x702, 0x05e, 0x04e, 0x404, 0x04d, 0x309, 0x405, 0x00e, 0x30d, 0x506, 0x30a, 0x408, 0x02e, 0x40c, 0x03e } },
    { 30, 0, 1, 6, { 6, 6, 6 }, { 0x500, 0x04d, 0x00e, 0x01e, 0x04a, 0x501, 0x059, 0x05a, 0x02e, 0x049, 0x502, 0x05d, 0x03e, 0x05e, 0x04e, 0x504, 0x309, 0x505, 0x30d, 0x506, 0x30a, 0x508, 0x50c } }
};

inline int extend(int v, unsigned bits) { const int top = 1 << (bits - 1); return ((v & ((1 << bits) - 1)) ^ top) - top; }

inline int widen(int v, unsigned bits, bool isSigned)
{
    if (!isSigned) {
        if (bits >= 15 || v == 0) return v;
        return v == (1 << bits) - 1 ? 0xFFFF : ((v << 15) + 0x4000) >> (bits - 1);
    }
    if (bits >= 16 || v == 0) return v;
    const int size = v < 0 ? -v : v, wide = size >= (1 << (bits - 1)) - 1 ? 0x7FFF : ((size << 15) + 0x4000) >> (bits - 1);
    return v < 0 ? -wide : wide;
}

} // namespace detail

// One 8 byte half of BC4 and BC5: 16 values.
inline void decodeChannel(const unsigned char* p, bool isSigned, float* out, unsigned stride)
{
    float level[8];
    if (isSigned) for (int i = 0; i < 2; ++i) { const int v = static_cast<signed char>(p[i]); level[i] = (v < -127 ? -127 : v) / 127.0f; }
    else for (int i = 0; i < 2; ++i) level[i] = p[i] / 255.0f;
    const bool eight = isSigned ? static_cast<signed char>(p[0]) > static_cast<signed char>(p[1]) : p[0] > p[1];
    const int steps = eight ? 7 : 5;
    for (int i = 1; i < steps; ++i) level[i + 1] = (level[0] * (steps - i) + level[1] * i) / steps;
    if (!eight) { level[6] = isSigned ? -1.0f : 0.0f; level[7] = 1.0f; }
    std::uint64_t index = 0;
    std::memcpy(&index, p + 2, 6);
    for (int i = 0; i < 16; ++i, index >>= 3) out[i * stride] = level[index & 7];
}

inline void decodeBC4(const unsigned char* p, bool isSigned, Texel* out)
{
    for (int i = 0; i < 16; ++i) out[i] = { { 0.0f, 0.0f, 0.0f, 1.0f } };
    decodeChannel(p, isSigned, &out[0].v[0], 4);
}

inline void decodeBC5(const unsigned char* p, bool isSigned, Texel* out)
{
    decodeBC4(p, isSigned, out);
    decodeChannel(p + 8, isSigned, &out[0].v[1], 4);
}

// Bytes red, green, blue, alpha. A block that no encoder may write is 0 everywhere, as on the card.
inline void decodeBC7(const unsigned char* p, unsigned char out[16][4])
{
    using namespace detail;
    struct Mode { std::uint8_t groups, shape, turn, choose, colour, alpha, low, index, second; };   // bits of each part; low: 1 = one lowest bit for each end, 2 = one for each group
    static const Mode kMode[8] = {
        { 3, 4, 0, 0, 4, 0, 1, 3, 0 }, { 2, 6, 0, 0, 6, 0, 2, 3, 0 }, { 3, 6, 0, 0, 5, 0, 0, 2, 0 }, { 2, 6, 0, 0, 7, 0, 1, 2, 0 },
        { 1, 0, 2, 1, 5, 6, 0, 2, 3 }, { 1, 0, 2, 0, 7, 8, 0, 2, 2 }, { 1, 0, 0, 0, 7, 7, 1, 4, 0 }, { 2, 6, 0, 0, 5, 5, 1, 2, 0 }
    };
    std::memset(out, 0, 64);
    Bits bits(p);
    unsigned number = 0;
    while (number < 8 && !bits.take(1)) ++number;
    if (number == 8) return;
    const Mode& m = kMode[number];
    const unsigned shape = bits.take(m.shape), turn = bits.take(m.turn), choose = bits.take(m.choose), ends = 2u * m.groups;
    unsigned end[6][4];
    for (unsigned c = 0; c < 4; ++c)
        for (unsigned e = 0; e < ends; ++e) end[e][c] = c < 3 ? bits.take(m.colour) : m.alpha ? bits.take(m.alpha) : 255u;
    unsigned low[6] = {};
    if (m.low == 1) for (unsigned e = 0; e < ends; ++e) low[e] = bits.take(1);
    if (m.low == 2) for (unsigned e = 0; e < ends; e += 2) low[e] = low[e + 1] = bits.take(1);
    for (unsigned e = 0; e < ends; ++e)
        for (unsigned c = 0; c < (m.alpha ? 4u : 3u); ++c) {
            unsigned have = c < 3 ? m.colour : m.alpha, v = end[e][c];
            if (m.low) { v = v << 1 | low[e]; ++have; }
            v <<= 8 - have;
            end[e][c] = v | v >> have;
        }
    unsigned first[16], second[16];
    for (unsigned i = 0; i < 16; ++i) first[i] = bits.take(m.index - (shortIndex(m.groups, shape, i) ? 1 : 0));
    for (unsigned i = 0; i < 16 && m.second; ++i) second[i] = bits.take(m.second - (i == 0 ? 1 : 0));
    for (unsigned i = 0; i < 16; ++i) {
        const unsigned g = 2 * groupOf(m.groups, shape, i);
        unsigned colour = kShare[m.index - 2][first[i]], alpha = colour;
        if (m.second) {
            alpha = kShare[m.second - 2][second[i]];
            if (choose) { const unsigned swap = colour; colour = alpha; alpha = swap; }
        }
        for (unsigned c = 0; c < 4; ++c) {
            const unsigned share = c < 3 ? colour : alpha;
            out[i][c] = static_cast<unsigned char>((end[g][c] * (64 - share) + end[g + 1][c] * share + 32) >> 6);
        }
        if (turn) { const unsigned char swap = out[i][3]; out[i][3] = out[i][turn - 1]; out[i][turn - 1] = swap; }
    }
}

// Half floats, sign and all, red, green, blue. A block that no encoder may write is 0.
inline void decodeBC6H(const unsigned char* p, bool isSigned, std::uint16_t out[16][3])
{
    using namespace detail;
    std::memset(out, 0, 96);
    Bits bits(p);
    unsigned number = bits.take(2);
    if (number > 1) number |= bits.take(3) << 2;
    const Mode6* m = nullptr;
    for (const Mode6& each : kMode6) if (each.number == number) m = &each;
    if (!m) return;
    int end[4][3] = {};
    for (const std::uint16_t f : m->field) if (f) end[(f >> 2) & 3][f & 3] |= static_cast<int>(bits.take((f >> 8) + 1)) << ((f >> 4) & 15);
    const unsigned groups = m->twoGroups ? 2 : 1, shape = m->twoGroups ? bits.take(5) : 0, index = m->twoGroups ? 3 : 4;
    for (unsigned c = 0; c < 3; ++c) {
        if (isSigned) end[0][c] = extend(end[0][c], m->bits);
        for (unsigned e = 1; e < 2 * groups; ++e) {
            if (isSigned || m->relative) end[e][c] = extend(end[e][c], m->step[c]);
            if (m->relative) {
                end[e][c] = (end[0][c] + end[e][c]) & ((1 << m->bits) - 1);
                if (isSigned) end[e][c] = extend(end[e][c], m->bits);
            }
        }
        for (unsigned e = 0; e < 2 * groups; ++e) end[e][c] = widen(end[e][c], m->bits, isSigned);
    }
    for (unsigned i = 0; i < 16; ++i) {
        const int share = kShare[index - 2][bits.take(index - (shortIndex(groups, shape, i) ? 1 : 0))];
        const unsigned g = 2 * groupOf(groups, shape, i);
        for (unsigned c = 0; c < 3; ++c) {
            const int v = (end[g][c] * (64 - share) + end[g + 1][c] * share + 32) >> 6;
            out[i][c] = static_cast<std::uint16_t>(!isSigned ? (v * 31) >> 6 : v < 0 ? 0x8000 | ((-v * 31) >> 5) : (v * 31) >> 5);
        }
    }
}

} // namespace bf2blocks
