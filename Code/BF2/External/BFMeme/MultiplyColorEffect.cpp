#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme ColorEffect family.
#include "MultiplyColorEffect.h"
#if !DEDICATED
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x007C9670; helper name [INFERRED]. Each store precedes the next color read.
void multiplyColor(Quad* quad, const Color* color)
{
    using namespace bf2x87;
    quad->corners[0].color.r = store(mul(wide(quad->corners[0].color.r), wide(color->r)));
    quad->corners[0].color.g = store(mul(wide(color->g), wide(quad->corners[0].color.g)));
    quad->corners[0].color.b = store(mul(wide(color->b), wide(quad->corners[0].color.b)));
    quad->corners[0].color.a = store(mul(wide(color->a), wide(quad->corners[0].color.a)));
    for (int i = 1; i != 4; ++i)
    {
        auto& corner = quad->corners[i];
        corner.color.r = store(mul(wide(corner.color.r), wide(color->r)));
        corner.color.g = store(mul(wide(corner.color.g), wide(color->g)));
        corner.color.b = store(mul(wide(corner.color.b), wide(color->b)));
        corner.color.a = store(mul(wide(corner.color.a), wide(color->a)));
    }
}
// BF2.exe 0x00834EA0
bool MultiplyColorEffect::drawCharacter(System* system, int character, FontHandle font,
                                        int index, Quad* quad, RenderContext* context)
{
    multiplyColor(quad, &m_color);
    return Effect::drawCharacter(system, character, font, index, quad, context);
}
// BF2.exe 0x00834EE0
bool MultiplyColorEffect::drawTexture(System* system, TextureHandle texture, Quad* quad, RenderContext* context)
{
    multiplyColor(quad, &m_color);
    return Effect::drawTexture(system, texture, quad, context);
}
// BF2.exe 0x00835590
TypeDescriptor* MultiplyColorEffect::getClassType()
{
    // BF2.exe 0x00835740 create (four ones, ColorEffect constructor inlined);
    // BF2.exe 0x00835490 addInstance; BF2.exe 0x008354A0 removeInstance;
    // BF2.exe 0x008354B0 getInstanceCount. Metadata table 0x0094DCB8.
    static ClassTypeDescriptor<MultiplyColorEffect, ColorEffect> type("dice::meme::MultiplyColorEffect");
    return &type;
}
// BF2.exe 0x00835590
TypeDescriptor* MultiplyColorEffect::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00871510
TypeDescriptor* const registeredMultiplyColorEffectType = MultiplyColorEffect::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(MultiplyColorEffect) == 20, "client MultiplyColorEffect storage");
#endif
} }
#endif
