// [INFERRED] shared BFMeme drawing value type and path. Binary layout matches
// client constructors7732D0/7733D0 and RendDX9 QuadDrawer's192-byte request.
#ifndef BFMEME_QUAD_H
#define BFMEME_QUAD_H
#include "Style.h"
#if !DEDICATED
#include <cstddef>
#include <cstdint>
namespace dice { namespace meme {
struct Color { float r, g, b, a; };
struct QuadCorner
{
    // Interpolates position and colour; leaves the final unused word untouched.
    void interpolate(const QuadCorner* first, const QuadCorner* second, float weight);
    float x, y, z;
    Color color;
    float unused; // The two constructors do not write this final word.
};
struct Quad
{
    Quad();
    Quad(const Rect* bounds, const Rect* clip);
    Quad(const Rect* bounds, const Rect* clip, const Color* color);

    const Rect* clip;                           // +00; renderer uses first4floats
    unsigned char blend;                        // +04
    unsigned char padding05[3];                 // untouched
    int state08, state0c, state10, state14;      // +08..+14
    unsigned char state18;                      // +18
    unsigned char padding19[3];                 // untouched
    TextureHandle texture2;                     // +1C, texture handle; RendDX9 reads an IMemeTexture*
    // +20..+3C: eight words every constructor zeroes and the retail renderer never reads.
    // [CHOSEN, not recovered] OpenBF2 mod: the first one carries the SDF text mode
    // (QuadTextEffect.h); RendDX9's QuadDrawRequest names the same word.
    std::uint32_t textEffect;                   // +20
    std::uint32_t state24[7];                   // +24..+3C, all zeroed
    QuadCorner corners[4];                      // +40,+60,+80,+A0
};
#if defined(_M_IX86)
static_assert(offsetof(Quad, textEffect) == 0x20, "x86 Quad textEffect at +0x20");
static_assert(offsetof(Quad, corners) == 0x40, "x86 Quad corners at +0x40");
#endif

// Shared drawing helpers, names and placement [INFERRED]. Both are free
// functions taking the Quad in ECX; every caller in this image is a menu/HUD
// node (Bf2MenuMapNode774xxx, Bf2PictureNode7ACxxx, Bf2CompassNode7CFxxx,
// Bf2ObjectMarkerNode7CCxxx).
void rotateQuad(Quad*, const float center[2], float radians);
void colorQuad(Quad*, const Color*);
void multiplyColor(Quad*, const Color*); // BF2.exe 0x007C9670; sequential component stores
void translateQuad(Quad*, float dx, float dy, float dz);
void setQuadBounds(Quad*, float x, float y, float width, float height);

// RendDX9's own copies of further Quad / Rect / Color helpers (PE 0x101C4B30..0x101C5210). Every body
// below is unreachable in 1.50: no code or data references. Names and placement are [INFERRED].

void quadCenter(const Quad*, float out[3]);                 // PE 0x101C4E50
void expandQuad(Quad*, const float margin[2]);              // PE 0x101C5060
void flipQuadHorizontal(Quad*);                             // PE 0x101C50D0
void flipQuadVertical(Quad*);                               // PE 0x101C5210
bool clipRect(Rect* rect, const Rect* bounds);              // PE 0x101C4BE0
bool streamColor(Color* color, Stream*);                    // PE 0x101C4B30
bool streamRect(Rect* rect, Stream*);                       // PE 0x101C4CC0
// BF2.exe 0x007C1B60; name [INFERRED]. Edges and unordered comparisons pass.
bool pointInRectangle(const float* point, const Rect* bounds);
} }
#endif
#endif
