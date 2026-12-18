#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED]. Descriptor literals establish both class identities.
#include "VertexColorEffect.h"
#if !DEDICATED
#include "Stream.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x00835610; also inlined by factory BF2.exe 0x00835770.
VertexColorEffect::VertexColorEffect()
{
    for (auto& color : m_colors) color = Color{1.0f, 1.0f, 1.0f, 1.0f};
}
// BF2.exe 0x00835520
unsigned int VertexColorEffect::getObjectSize() { return sizeof(VertexColorEffect); }
// BF2.exe 0x008357D0
TypeDescriptor* VertexColorEffect::getClassType()
{
    // Table 0x0094DCF8: BF2.exe 0x00835770 create;
    // BF2.exe 0x008354F0 addInstance; BF2.exe 0x00835500 removeInstance;
    // BF2.exe 0x00835510 getInstanceCount; BF2.exe 0x00835520 getInstanceSize.
    static ClassTypeDescriptor<VertexColorEffect, Effect> type("dice::meme::VertexColorEffect");
    return &type;
}
// BF2.exe 0x008357D0
TypeDescriptor* VertexColorEffect::getType() { return getClassType(); }
// BF2.exe 0x00835690
TypeDescriptor* MultiplyVertexColorEffect::getClassType()
{
    // Table 0x0094DD18: BF2.exe 0x00835830 create calls BF2.exe 0x00835610;
    // BF2.exe 0x00835530 addInstance; BF2.exe 0x00835540 removeInstance;
    // BF2.exe 0x00835550 getInstanceCount; BF2.exe 0x00835520 getInstanceSize.
    // The descriptor's base getter 0x0082FF60 names Effect.
    static ClassTypeDescriptor<MultiplyVertexColorEffect, Effect> type("dice::meme::MultiplyVertexColorEffect");
    return &type;
}
// BF2.exe 0x00835690
TypeDescriptor* MultiplyVertexColorEffect::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008715B0; BF2.exe 0x00871600.
TypeDescriptor* const registeredVertexColorEffectType = VertexColorEffect::getClassType();
TypeDescriptor* const registeredMultiplyVertexColorEffectType = MultiplyVertexColorEffect::getClassType();
}
// BF2.exe 0x00835100
bool VertexColorEffect::streamProperties(System* system, Stream* stream)
{
    if (!Effect::streamProperties(system, stream)) return false;
    return stream->streamFloat(&m_colors[0].r, "Top left red")
        && stream->streamFloat(&m_colors[0].g, "Top left green")
        && stream->streamFloat(&m_colors[0].b, "Top left blue")
        && stream->streamFloat(&m_colors[0].a, "Top left alpha")
        && stream->streamFloat(&m_colors[1].r, "Top right red")
        && stream->streamFloat(&m_colors[1].g, "Top right green")
        && stream->streamFloat(&m_colors[1].b, "Top right blue")
        && stream->streamFloat(&m_colors[1].a, "Top right alpha")
        && stream->streamFloat(&m_colors[2].r, "Bottom right red")
        && stream->streamFloat(&m_colors[2].g, "Bottom right green")
        && stream->streamFloat(&m_colors[2].b, "Bottom right blue")
        && stream->streamFloat(&m_colors[2].a, "Bottom right alpha")
        && stream->streamFloat(&m_colors[3].r, "Bottom left red")
        && stream->streamFloat(&m_colors[3].g, "Bottom left green")
        && stream->streamFloat(&m_colors[3].b, "Bottom left blue")
        && stream->streamFloat(&m_colors[3].a, "Bottom left alpha");
}
// BF2.exe 0x00834FC0
bool VertexColorEffect::drawCharacter(System* system, int character, FontHandle font,
                                      int index, Quad* quad, RenderContext* context)
{
    for (int i = 0; i != 4; ++i) quad->corners[i].color = m_colors[i];
    return Effect::drawCharacter(system, character, font, index, quad, context);
}
// BF2.exe 0x00835060
bool VertexColorEffect::drawTexture(System* system, TextureHandle texture, Quad* quad, RenderContext* context)
{
    for (int i = 0; i != 4; ++i) quad->corners[i].color = m_colors[i];
    return Effect::drawTexture(system, texture, quad, context);
}
// BF2.exe 0x00835290
bool MultiplyVertexColorEffect::drawCharacter(System* system, int character, FontHandle font,
                                              int index, Quad* quad, RenderContext* context)
{
    using namespace bf2x87;
    for (int i = 0; i != 4; ++i)
    {
        Color& output = quad->corners[i].color;
        output.r = store(mul(wide(m_colors[i].r), wide(output.r)));
        output.g = store(mul(wide(m_colors[i].g), wide(output.g)));
        output.b = store(mul(wide(m_colors[i].b), wide(output.b)));
        output.a = store(mul(wide(m_colors[i].a), wide(output.a)));
    }
    return Effect::drawCharacter(system, character, font, index, quad, context);
}
// BF2.exe 0x00835380
bool MultiplyVertexColorEffect::drawTexture(System* system, TextureHandle texture, Quad* quad, RenderContext* context)
{
    using namespace bf2x87;
    for (int i = 0; i != 4; ++i)
    {
        Color& output = quad->corners[i].color;
        output.r = store(mul(wide(m_colors[i].r), wide(output.r)));
        output.g = store(mul(wide(m_colors[i].g), wide(output.g)));
        output.b = store(mul(wide(m_colors[i].b), wide(output.b)));
        output.a = store(mul(wide(m_colors[i].a), wide(output.a)));
    }
    return Effect::drawTexture(system, texture, quad, context);
}
#if defined(_M_IX86)
static_assert(sizeof(VertexColorEffect) == 68, "client VertexColorEffect storage");
static_assert(sizeof(MultiplyVertexColorEffect) == 68, "client MultiplyVertexColorEffect storage");
#endif
} }
#endif
