#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the attested BFMeme Style.cpp.
#include "RightAlignedStyle.h"
#if !DEDICATED
#include "Data.h"
#include "Effect.h"
#include "Quad.h"
#include "System.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x0082F050: factory passes a null name and zero font to Style.
RightAlignedStyle::RightAlignedStyle() : Style(nullptr, 0) {}
// BF2.exe 0x0082F230
TypeDescriptor* RightAlignedStyle::getClassType()
{
    // Table 0x0094B84C: BF2.exe 0x0082F040 getBaseType; BF2.exe 0x0082F050 create;
    // BF2.exe 0x0082F080 addInstance; BF2.exe 0x0082F090 removeInstance;
    // BF2.exe 0x0082F0A0 getInstanceCount.
    static ClassTypeDescriptor<RightAlignedStyle, Style> type("dice::meme::RightAlignedStyle");
    return &type;
}
// BF2.exe 0x0082F230
TypeDescriptor* RightAlignedStyle::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00870770: eager descriptor registration, shared with the lazy getter.
TypeDescriptor* const registeredRightAlignedStyleType = RightAlignedStyle::getClassType();
}

// BF2.exe 0x0082F0B0
void RightAlignedStyle::drawText(System* system, Data* data, int elementIndex,
                                const Rect* bounds, const Rect* clip, RenderContext* context)
{
    using namespace bf2x87;
    float x = store(add(wide(bounds->x), wide(bounds->width)));
    float y = bounds->y;
    const float left = bounds->x;
    const float bottom = store(add(wide(y), wide(bounds->height)));
    const float lineHeight = system->getFontHeight(m_font);
    y = store(add(wide(lineHeight), wide(y)));
    const int length = data->getStringLength(system); // scalar text length, even for indexed drawing
    Rect glyphBounds{0.0f, 0.0f, 0.0f, 0.0f, bounds->z};
    prepareFont();
    for (int index = length - 1; index >= 0; --index)
    {
        const int character = data->getCharacterElement(system, elementIndex, index);
        if (character == 13)
        {
            x = store(add(wide(bounds->x), wide(bounds->width)));
            continue;
        }
        if (character != 10)
        {
            GlyphMetrics metrics;
            system->getGlyphMetrics(character, m_font, &metrics);
            glyphBounds.height = metrics.height;
            x = store(sub(wide(x), add(wide(metrics.rightBearing), wide(metrics.width))));
            glyphBounds.width = metrics.width;
            positionGlyph(&glyphBounds, &metrics, &x, &y);
            Quad glyph(&glyphBounds, clip);
            if (!drawContextCharacter(context, system, character, m_font, index, &glyph)) return;
            const Real nextX = sub(wide(x), wide(metrics.leftBearing));
            x = store(nextX);
            // TEST AH,5 / JP also continues on an unordered comparison.
            if (!(nextX < wide(left))) continue;
            x = store(add(wide(bounds->x), wide(bounds->width)));
        }
        const Real nextY = add(wide(lineHeight), wide(y));
        y = store(nextY);
        if (nextY >= wide(bottom)) return;
    }
}
#if defined(_M_IX86)
static_assert(sizeof(RightAlignedStyle) == 24, "client RightAlignedStyle storage");
#endif
} }
#endif
