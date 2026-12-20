#include "ColorEffect.h"
#if !DEDICATED
#include "Stream.h"
#include "TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x00835560
ColorEffect::ColorEffect(float red, float green, float blue, float alpha)
    : m_color{red, green, blue, alpha} {}
ColorEffect::~ColorEffect() {} // 835660 -> RuntimeObject destructor
// BF2.exe 0x00835700
TypeDescriptor* ColorEffect::getClassType()
{
    // BF2.exe 0x00835460 addInstance.
    // BF2.exe 0x00835470 removeInstance.
    // BF2.exe 0x00835480 getInstanceCount.
    static ClassTypeDescriptor<ColorEffect, Effect> type("dice::meme::ColorEffect");
    return &type;
}
TypeDescriptor* ColorEffect::getType() { return getClassType(); }
unsigned int ColorEffect::getObjectSize() { return sizeof(ColorEffect); }
Color* ColorEffect::getColor() { return &m_color; }
// BF2.exe 0x00834E60
bool ColorEffect::streamProperties(System* system, Stream* stream)
{
    if (!Effect::streamProperties(system, stream)) return false;
    return stream->streamFloat(&m_color.r, "Red")
        && stream->streamFloat(&m_color.g, "Green")
        && stream->streamFloat(&m_color.b, "Blue")
        && stream->streamFloat(&m_color.a, "Alpha");
}
// BF2.exe 0x00834DF0
bool ColorEffect::drawCharacter(System* system, int character, FontHandle font,
                                int elementIndex, Quad* quad, RenderContext* context)
{
    for (auto& corner : quad->corners) corner.color = m_color;
    return Effect::drawCharacter(system, character, font, elementIndex, quad, context);
}
// BF2.exe 0x00834E30
bool ColorEffect::drawTexture(System* system, TextureHandle texture, Quad* quad, RenderContext* context)
{
    for (auto& corner : quad->corners) corner.color = m_color;
    return Effect::drawTexture(system, texture, quad, context);
}
#if defined(_M_IX86)
static_assert(sizeof(ColorEffect) == 20, "Native x86 ColorEffect layout");
#endif
} }
#endif

