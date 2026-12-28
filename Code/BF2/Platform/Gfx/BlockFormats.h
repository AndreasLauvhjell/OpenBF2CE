// [CHOSEN, not recovered] Texture formats that Direct3D 9 does not have: BC4, BC5, BC6H and BC7. Only the DX11 and DX12 renderer can load them.
//
// The engine names a format with a D3DFORMAT, so each new one has a number made of four letters here. A file never holds these letters for BC6H and BC7: tools write them with the
// longer DDS header ("DX10", 20 bytes more), which names a DXGI format. bf2blocks::readDx10 turns that name into the D3DFORMAT.
#pragma once
#include <cstddef>
#include <cstdint>

namespace bf2blocks {

constexpr unsigned letters(char a, char b, char c, char d)
{
    return static_cast<unsigned char>(a) | static_cast<unsigned>(static_cast<unsigned char>(b)) << 8 | static_cast<unsigned>(static_cast<unsigned char>(c)) << 16 |
           static_cast<unsigned>(static_cast<unsigned char>(d)) << 24;
}

// D3DFORMAT numbers. A shader reads: BC4 = (red, 0, 0, 1), BC5 = (red, green, 0, 1), BC6H = (red, green, blue, 1), BC7 = all four.
enum : unsigned {
    BC4 = letters('B', 'C', '4', 'U'), BC4Signed = letters('B', 'C', '4', 'S'),
    BC5 = letters('B', 'C', '5', 'U'), BC5Signed = letters('B', 'C', '5', 'S'),
    BC6H = letters('B', 'C', '6', 'U'), BC6HSigned = letters('B', 'C', '6', 'S'),
    BC7 = letters('B', 'C', '7', 'U')
};

// Bytes of a block of 4 x 4 texels, 0 = not one of the formats above.
constexpr unsigned blockBytes(unsigned format)
{
    return format == BC4 || format == BC4Signed ? 8u : format == BC5 || format == BC5Signed || format == BC6H || format == BC6HSigned || format == BC7 ? 16u : 0u;
}
constexpr bool isNew(unsigned format) { return blockBytes(format) != 0; }

constexpr unsigned ShortHeader = 128, LongHeader = 148;     // bytes before the first texel of a DDS file

inline unsigned word(const unsigned char* p) { return p[0] | static_cast<unsigned>(p[1]) << 8 | static_cast<unsigned>(p[2]) << 16 | static_cast<unsigned>(p[3]) << 24; }

// The file has the longer header. Needs the first 88 bytes.
inline bool hasLongHeader(const unsigned char* p, std::size_t size)
{
    return size >= 88 && word(p) == letters('D', 'D', 'S', ' ') && (word(p + 80) & 4) != 0 && word(p + 84) == letters('D', 'X', '1', '0');
}

// Letters of older tools for BC4 and BC5 in the short header. 0 = none of them.
constexpr unsigned fromLetters(unsigned code)
{
    return code == letters('B', 'C', '4', 'U') || code == letters('A', 'T', 'I', '1') ? static_cast<unsigned>(BC4) : code == letters('B', 'C', '4', 'S') ? static_cast<unsigned>(BC4Signed)
         : code == letters('B', 'C', '5', 'U') || code == letters('A', 'T', 'I', '2') ? static_cast<unsigned>(BC5) : code == letters('B', 'C', '5', 'S') ? static_cast<unsigned>(BC5Signed) : 0u;
}

// The D3DFORMAT for a DXGI_FORMAT, 0 = not supported. The "sRGB" kinds count as the plain ones: the game works with the numbers as they are in the file, as it does with DXT.
constexpr unsigned fromDxgi(unsigned dxgi)
{
    return dxgi == 98 || dxgi == 99 ? static_cast<unsigned>(BC7) : dxgi == 95 ? static_cast<unsigned>(BC6H) : dxgi == 96 ? static_cast<unsigned>(BC6HSigned)
         : dxgi == 80 ? static_cast<unsigned>(BC4) : dxgi == 81 ? static_cast<unsigned>(BC4Signed) : dxgi == 83 ? static_cast<unsigned>(BC5) : dxgi == 84 ? static_cast<unsigned>(BC5Signed)
         : dxgi == 71 || dxgi == 72 ? letters('D', 'X', 'T', '1') : dxgi == 74 || dxgi == 75 ? letters('D', 'X', 'T', '3') : dxgi == 77 || dxgi == 78 ? letters('D', 'X', 'T', '5')
         : dxgi == 28 || dxgi == 29 ? 32u /* A8B8G8R8 */ : dxgi == 87 || dxgi == 91 ? 21u /* A8R8G8B8 */ : dxgi == 88 || dxgi == 93 ? 22u /* X8R8G8B8 */
         : dxgi == 10 ? 113u /* A16B16G16R16F */ : dxgi == 2 ? 116u /* A32B32G32R32F */ : dxgi == 11 ? 36u /* A16B16G16R16 */ : 0u;
}
constexpr unsigned toDxgi(unsigned format)                  // only the new ones, 0 = another format
{
    return format == BC7 ? 98u : format == BC6H ? 95u : format == BC6HSigned ? 96u : format == BC4 ? 80u : format == BC4Signed ? 81u : format == BC5 ? 83u : format == BC5Signed ? 84u : 0u;
}

struct Dx10 { unsigned format; bool cube; };                // format 0 = the game cannot use the file
// Needs the first LongHeader bytes of a file with hasLongHeader. An array of pictures is refused.
inline Dx10 readDx10(const unsigned char* p)
{
    const unsigned kind = word(p + 132);
    const bool one = word(p + 140) <= 1 && (kind == 3 || kind == 4);
    return { one ? fromDxgi(word(p + 128)) : 0u, (word(p + 136) & 4) != 0 };
}

} // namespace bf2blocks
