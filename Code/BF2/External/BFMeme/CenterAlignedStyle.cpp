#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the attested BFMeme Style.cpp.
#include "CenterAlignedStyle.h"
#if !DEDICATED
#include "Data.h"
#include "Effect.h"
#include "Quad.h"
#include "System.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x0082F270
CenterAlignedStyle::CenterAlignedStyle() : Style(nullptr, 0) {}
// BF2.exe 0x0082F490
TypeDescriptor* CenterAlignedStyle::getClassType()
{
    // Table 0x0094B8EC: BF2.exe 0x0082F270 create; BF2.exe 0x0082F2A0 addInstance;
    // BF2.exe 0x0082F2B0 removeInstance; BF2.exe 0x0082F2C0 getInstanceCount.
    static ClassTypeDescriptor<CenterAlignedStyle, Style> type("dice::meme::CenterAlignedStyle");
    return &type;
}
// BF2.exe 0x0082F490
TypeDescriptor* CenterAlignedStyle::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008707B0
TypeDescriptor* const registeredCenterAlignedStyleType = CenterAlignedStyle::getClassType();
}

// BF2.exe 0x0082F2D0
void CenterAlignedStyle::drawText(System* system, Data* data, int elementIndex,
                                 const Rect* bounds, const Rect* clip, RenderContext* context)
{
    using namespace bf2x87;
    float y = bounds->y;
    const float lineHeight = system->getFontHeight(m_font);
    y = store(add(wide(lineHeight), wide(y)));
    Rect glyphBounds{0.0f, 0.0f, 0.0f, 0.0f, bounds->z};
    prepareFont();
    float width = 0.0f;
    int start = 0;
    int index = 0;
    for (;; ++index)
    {
        const int character = data->getCharacterElement(system, elementIndex, index);
        if (character && character != 10)
        {
            if (character == 13) continue;
            GlyphMetrics metrics;
            system->getGlyphMetrics(character, m_font, &metrics);
            width = store(add(add(add(wide(metrics.rightBearing), wide(metrics.width)),
                                  wide(metrics.leftBearing)), wide(width)));
            continue;
        }
        float x = store(add(mul(sub(wide(bounds->width), wide(width)), wide(0.5f)), wide(bounds->x)));
        for (; start < index; ++start)
        {
            const int glyphCharacter = data->getCharacterElement(system, elementIndex, start);
            if (glyphCharacter == 13 || glyphCharacter == 10) continue;
            GlyphMetrics metrics;
            system->getGlyphMetrics(glyphCharacter, m_font, &metrics);
            glyphBounds.height = metrics.height;
            x = store(add(wide(metrics.leftBearing), wide(x)));
            glyphBounds.width = metrics.width;
            positionGlyph(&glyphBounds, &metrics, &x, &y);
            Quad glyph(&glyphBounds, clip);
            if (!drawContextCharacter(context, system, glyphCharacter, m_font, start, &glyph)) return;
            x = store(add(add(wide(metrics.rightBearing), wide(metrics.width)), wide(x)));
        }
        if (!character) return;
        y = store(add(wide(lineHeight), wide(y)));
        start = index; // the next drawing pass visits this newline again
        width = 0.0f;
    }
}
#if defined(_M_IX86)
static_assert(sizeof(CenterAlignedStyle) == 24, "client CenterAlignedStyle storage");
#endif
} }
#endif
