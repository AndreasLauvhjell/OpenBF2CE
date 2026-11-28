// [CHOSEN, not recovered] OpenBF2 mod: signed-distance-field (SDF) text.
//
// The client marks a glyph quad as SDF text in Quad::textEffect (+0x20), a word that every retail
// Quad constructor zeroes and that the retail renderer never reads. RendDX9's QuadDrawer reads the
// same word from its request and picks an SDF pass in PortedMenuShader. Shared by BF2.exe and
// RendDX9, so it must stay dependency-free.
//
// A font is an SDF font when its file name ends in "Sdf_<size>.dif" (for example
// Fonts/ingameChatFontSdf_8.dif). Its alpha channel holds the signed distance to the glyph edge
// instead of coverage: 0.5 is the edge, larger is inside.
#ifndef BFMEME_QUAD_TEXT_EFFECT_H
#define BFMEME_QUAD_TEXT_EFFECT_H

namespace dice { namespace meme {

enum QuadTextEffect
{
    QuadTextEffectNone = 0,       // retail: plain textured quad
    QuadTextEffectSdfFill = 1,    // SDF glyph, fill only
    QuadTextEffectSdfOutline = 2  // SDF glyph, fill plus the retail 1-unit grey outline
};

} }

#endif
