// [INFERRED] client Font/DifFont/BitmapFont source placement. All five virtual
// bodies of each class are instruction-backed.
#include "Font.h"
#if !DEDICATED
#include "DifFontMetadata.h"
#include "../External/BFMeme/Quad.h"
#include "../External/BFMeme/QuadTextEffect.h"
#include "../GeomMisc/MenuRend/IMemeTexture.h"
#include "../External/base/cp1252.h"
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
namespace dice { namespace hfe { namespace menu {
namespace { int previousCharacter = 0; }           // PE A23DBC, shared across fonts
namespace {
// [CHOSEN, not recovered] Latin-1 text: fonts store the Windows-1252 characters of bytes
// 0x80-0x9F (euro sign, curly quotes, S/Z caron, ...) under their Unicode code points. A font
// that has the raw byte code keeps using it; otherwise the Unicode code point is tried.
DifGlyph* findGlyphCp1252(DifFontMetadata* metadata, int code)
{
    DifGlyph* glyph = metadata->findGlyph(code);
    if (!glyph && code >= 0x80 && code <= 0x9F)
        glyph = metadata->findGlyph(static_cast<int>(cp1252ByteToUnicode(static_cast<unsigned int>(code))));
    return glyph;
}
}
// BF2.exe 0x007D3800
Font::Font(const char* name) : m_name(name), m_references(0) {}
// BF2.exe 0x007D3830
Font::~Font() {}
bool Font::drawCharacter(int, meme::Quad*) { return false; }
float Font::getHeight() { return 0.0f; }
bool Font::getGlyphMetrics(int, meme::GlyphMetrics*) { return false; }
// BF2.exe 0x007D5240
float Font::getKerning(int, int) { return 0.0f; }

// [CHOSEN, not recovered] OpenBF2 mod: an SDF font's file name ends in "Sdf_<digits>.dif",
// compared without case (Fonts/ingameChatFontSdf_8.dif).
bool Font::isSdf() const
{
    const std::string& name = m_name;
    const std::size_t extension = name.size() >= 4 ? name.size() - 4 : std::string::npos;
    if (extension == std::string::npos || !(name[extension] == '.'
            && std::tolower(static_cast<unsigned char>(name[extension + 1])) == 'd'
            && std::tolower(static_cast<unsigned char>(name[extension + 2])) == 'i'
            && std::tolower(static_cast<unsigned char>(name[extension + 3])) == 'f'))
        return false;
    std::size_t position = extension;
    while (position > 0 && std::isdigit(static_cast<unsigned char>(name[position - 1])))
        --position;
    if (position == extension || position < 4 || name[position - 1] != '_')
        return false;
    return std::tolower(static_cast<unsigned char>(name[position - 4])) == 's'
        && std::tolower(static_cast<unsigned char>(name[position - 3])) == 'd'
        && std::tolower(static_cast<unsigned char>(name[position - 2])) == 'f';
}
bool Font::isSdfHandle(std::intptr_t handle)
{
    return handle && reinterpret_cast<const Font*>(handle)->isSdf();
}

DifFont::DifFont(const char* name) : Font(name), m_texture(0), m_metadata(0) {}
// BF2.exe 0x007D51B0: handwritten teardown with its deleting wrapper folded in.
DifFont::~DifFont()
{
    if (m_texture) m_texture->release();
    if (m_metadata) delete m_metadata;
}
// BF2.exe 0x007D50D0
float DifFont::getHeight() { return m_metadata->getLineHeight(); }
// BF2.exe 0x007D50E0
float DifFont::getKerning(int previous, int current)
{
    // [CHOSEN, not recovered] Latin-1 text: same sign-extension normalisation
    // as getGlyphMetrics, so kerning pairs with bytes 0x80-0xFF are found.
    if (previous < 0) previous = static_cast<unsigned char>(previous);
    if (current < 0) current = static_cast<unsigned char>(current);
    return m_metadata->getKerning(previous, current);
}
// BF2.exe 0x007D50F0
bool DifFont::getGlyphMetrics(int character, meme::GlyphMetrics* output)
{
    // [CHOSEN, not recovered] Latin-1 text: narrow list-box cells pass
    // sign-extended chars, so bytes 0x80-0xFF arrive negative. The recovered
    // body looked them up unchanged and missed, leaving the caller's metrics
    // stale while drawCharacter (which normalises) still drew the glyph into
    // a wrong-size quad. Normalise the same way drawCharacter does.
    if (character < 0) character = static_cast<unsigned char>(character);
    DifGlyph* glyph = findGlyphCp1252(m_metadata, character);
    if (!glyph)
    {
        previousCharacter = 0;
        return false;                             // output remains untouched
    }
    const float height = static_cast<float>(static_cast<int>(glyph->y1) - glyph->y0);
    const double kerning = previousCharacter ? getKerning(previousCharacter, character) : 0.0;
    const float left = static_cast<float>(std::floor(static_cast<double>(glyph->leftBearing) + kerning + 0.5));
    const float vertical = static_cast<float>(std::floor(static_cast<double>(glyph->verticalOffset)));
    const float right = glyph->rightBearing;
    const float width = glyph->width;
    output->leftBearing = left;
    output->width = width;
    output->height = height;
    previousCharacter = character;
    output->rightBearing = right;
    output->verticalOffset = vertical;
    return true;
}
// BF2.exe 0x007D4FA0
bool DifFont::drawCharacter(int character, meme::Quad* quad)
{
    const int lookup = character < 0 ? static_cast<unsigned char>(character) : character;
    DifGlyph* glyph = findGlyphCp1252(m_metadata, lookup);
    if (!glyph)
    {
        char decimal[20], hexadecimal[20];
        std::sprintf(decimal, "%d", lookup);
        std::sprintf(hexadecimal, "0x%X", lookup);
        return false;
    }
    if (character == 32) return true;
    const double uScale = 1.0 / static_cast<int>(m_metadata->getTextureWidth());
    const double vScale = 1.0 / static_cast<int>(m_metadata->getTextureHeight());
    const double bias = m_metadata->getScale() == 1.0f ? 0.009999999776482582 : 0.0;
    const float u0 = static_cast<float>((glyph->x0 + bias) * uScale);
    const float v0 = static_cast<float>((glyph->y0 + bias) * vScale);
    const float u1 = static_cast<float>((glyph->x1 + bias) * uScale);
    const float v1 = static_cast<float>((glyph->y1 + bias) * vScale);
    const int rawWidth = static_cast<int>(glyph->x1) - glyph->x0;
    quad->corners[1].x = static_cast<float>(static_cast<double>(quad->corners[1].x) - glyph->width);
    quad->corners[2].x = static_cast<float>(static_cast<double>(quad->corners[2].x) - glyph->width);
    quad->corners[1].x = static_cast<float>(static_cast<double>(rawWidth) + quad->corners[1].x);
    quad->corners[2].x = static_cast<float>(static_cast<double>(rawWidth) + quad->corners[2].x);
    // [CHOSEN, not recovered] OpenBF2 mod: an SDF glyph always reaches the renderer marked, so a
    // node that never asked for an outline still gets the SDF fill pass instead of drawing the
    // distance field as coverage. A node that asked for the outline has already set the mode.
    if (quad->textEffect == meme::QuadTextEffectNone && isSdf())
        quad->textEffect = meme::QuadTextEffectSdfFill;
    m_texture->drawUV(quad, u0, v0, u1, v1);
    return true;                                  // renderer result ignored
}

// BF2.exe 0x007D5200
BitmapFont::BitmapFont(const char* name)
    : Font(name), m_texture(0), m_height(0.0f), m_glyphs(new BitmapGlyph[256]) {}
// BF2.exe 0x007D5370: handwritten teardown with its deleting wrapper folded in.
BitmapFont::~BitmapFont()
{
    if (m_texture) m_texture->release();
    delete[] m_glyphs;
}
float BitmapFont::getHeight() { return m_height; }
// BF2.exe 0x007D5290
bool BitmapFont::getGlyphMetrics(int character, meme::GlyphMetrics* output)
{
    const float height = m_height;
    const double width = static_cast<double>(m_glyphs[character].width) / m_scaleU;
    output->leftBearing = 0.0f;
    output->rightBearing = 0.0f;
    output->verticalOffset = 0.0f;
    output->width = static_cast<float>(width);
    output->height = height;
    return true;
}
// BF2.exe 0x007D5250
bool BitmapFont::drawCharacter(int character, meme::Quad* quad)
{
    const BitmapGlyph& glyph = m_glyphs[character]; // retail has no index guard
    const float u1 = static_cast<float>(static_cast<double>(glyph.width) + glyph.u);
    const float v1 = static_cast<float>(static_cast<double>(glyph.height) + glyph.v);
    m_texture->drawUV(quad, glyph.u, glyph.v, u1, v1);
    return true;
}
#if defined(_M_IX86)
static_assert(sizeof(Font) == 32, "native x86 string-bearing Font");
static_assert(sizeof(DifFont) == 40, "native x86 DifFont");
static_assert(sizeof(BitmapFont) == 52, "native x86 BitmapFont");
#endif
static_assert(sizeof(BitmapGlyph) == 16, "four scalar glyph values");
} } }
#endif
