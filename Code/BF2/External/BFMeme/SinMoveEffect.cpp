#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme MoveEffect family.
#include "SinMoveEffect.h"
#if !DEDICATED
#include "Data.h"
#include "Node.h"
#include "Quad.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x00832760: both borrowed expressions are null.
SinMoveEffect::SinMoveEffect() : MoveEffect(nullptr, nullptr) {}
// BF2.exe 0x008326C0; descriptor 0x0094CB8C.
TypeDescriptor* SinMoveEffect::getClassType()
{
    // BF2.exe 0x00832760 create; BF2.exe 0x00832580 addInstance;
    // BF2.exe 0x00832590 removeInstance; BF2.exe 0x008325A0 getInstanceCount.
    static ClassTypeDescriptor<SinMoveEffect, MoveEffect> type("dice::meme::SinMoveEffect");
    return &type;
}
// BF2.exe 0x008326C0
TypeDescriptor* SinMoveEffect::getType() { return getClassType(); }
// BF2.exe 0x00834800
unsigned int SinMoveEffect::getObjectSize() { return sizeof(SinMoveEffect); }
namespace {
// BF2.exe 0x00870DF0
TypeDescriptor* const registeredSinMoveEffectType = SinMoveEffect::getClassType();
}
// BF2.exe 0x00832340
bool SinMoveEffect::drawCharacter(System* system, int character, FontHandle font, int index,
                                   Quad* quad, RenderContext* context)
{
    using namespace bf2x87;
    float angle = 0.0f;
    if (m_direction) angle = m_direction->getFloat(system);
    Real length = wide(0.0f);
    if (m_length) length = wide(m_length->getFloat(system)); // Reload after direction callback.
    const Real distance = mul(sub(wide(1.0f), sinValue(mul(wide(context->field18), wide(1.57075f)))), length);
    const float dx = store(-mul(cosValue(wide(angle)), distance));
    const float dy = store(mul(sinValue(wide(angle)), distance));
    translateQuad(quad, dx, dy, 0.0f);
    const Rect* const clip = quad->clip;
    if (clip)
    {
        Rect shifted = *clip;
        shifted.x = store(add(wide(shifted.x), wide(dx)));
        shifted.y = store(add(wide(shifted.y), wide(dy)));
        quad->clip = &shifted;
        const bool result = Effect::drawCharacter(system, character, font, index, quad, context);
        quad->clip = clip;
        return result;
    }
    return Effect::drawCharacter(system, character, font, index, quad, context);
}
// BF2.exe 0x00832450
bool SinMoveEffect::drawTexture(System* system, TextureHandle texture, Quad* quad, RenderContext* context)
{
    using namespace bf2x87;
    float angle = 0.0f;
    if (m_direction) angle = m_direction->getFloat(system);
    Real length = wide(0.0f);
    if (m_length) length = wide(m_length->getFloat(system));
    const Real distance = mul(sub(wide(1.0f), sinValue(mul(wide(context->field18), wide(1.57075f)))), length);
    const float dx = store(-mul(cosValue(wide(angle)), distance));
    const float dy = store(mul(sinValue(wide(angle)), distance));
    translateQuad(quad, dx, dy, 0.0f);
    const Rect* const clip = quad->clip;
    if (clip)
    {
        Rect shifted = *clip;
        shifted.x = store(add(wide(shifted.x), wide(dx)));
        shifted.y = store(add(wide(shifted.y), wide(dy)));
        quad->clip = &shifted;
        const bool result = Effect::drawTexture(system, texture, quad, context);
        quad->clip = clip;
        return result;
    }
    return Effect::drawTexture(system, texture, quad, context);
}
#if defined(_M_IX86)
static_assert(sizeof(SinMoveEffect) == 12, "client SinMoveEffect storage");
#endif
} }
#endif
