#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme Style family.
#include "SizedStyles.h"
#if !DEDICATED
#include "Data.h"
#include "Effect.h"
#include "Quad.h"
#include "Stream.h"
#include "System.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x00831450; factory BF2.exe 0x00831500 passes null, zero, and one.
SizeStyle::SizeStyle(const char* name, FontHandle font, float size) : Style(name, font), m_size(size) {}
// BF2.exe 0x00831A80
SingleLineSizeStyle::SingleLineSizeStyle() : SizeStyle(nullptr, 0, 1.0f) {}
// BF2.exe 0x008315A0
RowDistanceStyle::RowDistanceStyle() : Style(nullptr, 0), m_rowDistance(0.0f) {}
// BF2.exe 0x00831AE0; descriptor 0x0094C784.
TypeDescriptor* SizeStyle::getClassType()
{
    // BF2.exe 0x00831500 create; BF2.exe 0x00831540 addInstance;
    // BF2.exe 0x00831550 removeInstance; BF2.exe 0x00831560 getInstanceCount.
    static ClassTypeDescriptor<SizeStyle, Style> type("dice::meme::SizeStyle");
    return &type;
}
// BF2.exe 0x00831AE0
TypeDescriptor* SizeStyle::getType() { return getClassType(); }
// BF2.exe 0x007AAE80
unsigned int SizeStyle::getObjectSize() { return sizeof(SizeStyle); }
// BF2.exe 0x00831B20; descriptor 0x0094C7A4.
TypeDescriptor* SingleLineSizeStyle::getClassType()
{
    // BF2.exe 0x00831A80 create; BF2.exe 0x00831570 addInstance;
    // BF2.exe 0x00831580 removeInstance; BF2.exe 0x00831590 getInstanceCount.
    static ClassTypeDescriptor<SingleLineSizeStyle, SizeStyle> type("dice::meme::SingleLineSizeStyle");
    return &type;
}
// BF2.exe 0x00831B20
TypeDescriptor* SingleLineSizeStyle::getType() { return getClassType(); }
// BF2.exe 0x007AAE80
unsigned int SingleLineSizeStyle::getObjectSize() { return sizeof(SingleLineSizeStyle); }
// BF2.exe 0x00831B60; descriptor 0x0094C7C4.
TypeDescriptor* RowDistanceStyle::getClassType()
{
    // BF2.exe 0x008315A0 create; BF2.exe 0x008315E0 addInstance;
    // BF2.exe 0x008315F0 removeInstance; BF2.exe 0x00831600 getInstanceCount.
    static ClassTypeDescriptor<RowDistanceStyle, Style> type("dice::meme::RowDistanceStyle");
    return &type;
}
// BF2.exe 0x00831B60
TypeDescriptor* RowDistanceStyle::getType() { return getClassType(); }
// BF2.exe 0x007AAE80
unsigned int RowDistanceStyle::getObjectSize() { return sizeof(RowDistanceStyle); }
namespace {
// BF2.exe 0x00870BF0, BF2.exe 0x00870C30, BF2.exe 0x00870C80.
TypeDescriptor* const registeredSizeStyleType = SizeStyle::getClassType();
TypeDescriptor* const registeredSingleLineSizeStyleType = SingleLineSizeStyle::getClassType();
TypeDescriptor* const registeredRowDistanceStyleType = RowDistanceStyle::getClassType();
}
// BF2.exe 0x00831480
bool SizeStyle::streamProperties(System* system, Stream* stream)
{
    if (!Style::streamProperties(system, stream)) return false;
    return stream->streamFloat(&m_size, "Size constant") != false;
}
// BF2.exe 0x008314C0
bool RowDistanceStyle::streamProperties(System* system, Stream* stream)
{
    if (!Style::streamProperties(system, stream)) return false;
    return stream->streamFloat(&m_rowDistance, "Row distance") != false;
}
// BF2.exe 0x00831610
void SizeStyle::drawText(System* system, Data* data, int element, const Rect* bounds,
                         const Rect* clip, RenderContext* context)
{
    using namespace bf2x87;
    float x = bounds->x, y = bounds->y;
    const float right = store(add(wide(x), wide(bounds->width)));
    const float height = system->getFontHeight(m_font);
    y = store(add(mul(wide(height), wide(m_size)), wide(y)));
    Rect glyphBounds{0, 0, 0, 0, bounds->z};
    int index = 0;
    int character = data->getCharacterElement(system, element, index);
    while (character)
    {
        GlyphMetrics metrics;
        system->getGlyphMetrics(character, m_font, &metrics);
        const float width = store(mul(wide(metrics.width), wide(m_size)));
        glyphBounds.width = width;
        glyphBounds.height = store(mul(wide(metrics.height), wide(m_size)));
        x = store(add(mul(wide(metrics.leftBearing), wide(m_size)), wide(x)));
        glyphBounds.x = x;
        glyphBounds.y = store(sub(wide(y), mul(wide(metrics.verticalOffset), wide(m_size))));
        Quad glyph(&glyphBounds, clip);
        if (!drawContextCharacter(context, system, character, m_font, index, &glyph)) return;
        const Real nextX = add(add(mul(wide(metrics.rightBearing), wide(m_size)), wide(width)), wide(x));
        x = store(nextX);
        if (nextX >= wide(right)) return;
        character = data->getCharacterElement(system, element, ++index);
    }
}
// BF2.exe 0x00831750
void SingleLineSizeStyle::drawText(System* system, Data* data, int element, const Rect* bounds,
                                   const Rect* clip, RenderContext* context)
{
    using namespace bf2x87;
    float x = bounds->x, y = bounds->y;
    const float right = store(add(wide(x), wide(bounds->width)));
    const float height = system->getFontHeight(m_font);
    y = store(add(mul(wide(height), wide(m_size)), wide(y)));
    Rect glyphBounds{0, 0, 0, 0, bounds->z};
    int index = 0;
    int character = data->getCharacterElement(system, element, index);
    while (character)
    {
        GlyphMetrics metrics;
        system->getGlyphMetrics(character, m_font, &metrics);
        const float width = store(mul(wide(metrics.width), wide(m_size)));
        glyphBounds.width = width;
        glyphBounds.height = store(mul(wide(metrics.height), wide(m_size)));
        x = store(add(mul(wide(metrics.leftBearing), wide(m_size)), wide(x)));
        glyphBounds.x = x;
        glyphBounds.y = store(sub(wide(y), mul(wide(metrics.verticalOffset), wide(m_size))));
        Quad glyph(&glyphBounds, clip);
        if (!drawContextCharacter(context, system, character, m_font, index, &glyph)) return;
        const Real nextX = add(add(mul(wide(metrics.rightBearing), wide(m_size)), wide(width)), wide(x));
        x = store(nextX);
        if (nextX >= wide(right))
        {
            system->getGlyphMetrics('.', m_font, &metrics);
            const float dotWidth = store(mul(wide(metrics.width), wide(m_size)));
            glyphBounds.width = dotWidth;
            glyphBounds.height = store(mul(wide(metrics.height), wide(m_size)));
            Real pen = wide(x);
            for (int dot = 0; dot < 3; ++dot)
            {
                x = store(add(pen, mul(wide(metrics.leftBearing), wide(m_size))));
                glyphBounds.x = x;
                glyphBounds.y = store(sub(wide(y), mul(wide(metrics.verticalOffset), wide(m_size))));
                Quad ellipsis(&glyphBounds, clip);
                if (!drawContextCharacter(context, system, '.', m_font, index, &ellipsis)) return;
                pen = add(add(mul(wide(metrics.rightBearing), wide(m_size)), wide(dotWidth)), wide(x));
            }
            return;
        }
        character = data->getCharacterElement(system, element, ++index);
    }
}
// BF2.exe 0x00831920
void RowDistanceStyle::drawText(System* system, Data* data, int element, const Rect* bounds,
                                const Rect* clip, RenderContext* context)
{
    using namespace bf2x87;
    float x = bounds->x, y = bounds->y;
    const float right = store(add(wide(x), wide(bounds->width)));
    const float bottom = store(add(wide(y), wide(bounds->height)));
    const Real height = wide(system->getFontHeight(m_font));
    const float lineHeight = store(height);
    y = store(add(height, wide(y)));
    Rect glyphBounds{0, 0, 0, 0, bounds->z};
    int index = 0;
    int character = data->getCharacterElement(system, element, index);
    while (character)
    {
        if (character == 13) x = bounds->x;
        else
        {
            Real nextY;
            bool line = character == 10;
            if (line) nextY = add(wide(y), wide(m_rowDistance));
            else
            {
                GlyphMetrics metrics;
                system->getGlyphMetrics(character, m_font, &metrics);
                x = store(add(wide(metrics.leftBearing), wide(x)));
                glyphBounds.x = x;
                glyphBounds.width = metrics.width;
                glyphBounds.height = metrics.height;
                glyphBounds.y = store(sub(wide(y), wide(metrics.verticalOffset)));
                Quad glyph(&glyphBounds, clip);
                if (!drawContextCharacter(context, system, character, m_font, index, &glyph)) return;
                const Real nextX = add(add(wide(metrics.rightBearing), wide(metrics.width)), wide(x));
                x = store(nextX);
                if (nextX >= wide(right))
                {
                    x = bounds->x;
                    nextY = add(wide(lineHeight), wide(y));
                    line = true;
                }
            }
            if (line)
            {
                y = store(nextY);
                if (nextY >= wide(bottom)) return;
            }
        }
        character = data->getCharacterElement(system, element, ++index);
    }
}
#if defined(_M_IX86)
static_assert(sizeof(SizeStyle) == 28, "client SizeStyle storage");
static_assert(sizeof(SingleLineSizeStyle) == 28, "client SingleLineSizeStyle storage");
static_assert(sizeof(RowDistanceStyle) == 28, "client RowDistanceStyle storage");
#endif
} }
#endif
