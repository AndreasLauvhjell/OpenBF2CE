#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme Effect family.
#include "RotateEffect.h"
#if !DEDICATED
#include "Data.h"
#include "Node.h"
#include "Quad.h"
#include "Stream.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x00830050
RotateEffect::RotateEffect() : m_startAngle(nullptr), m_angleMultiplier(nullptr) {}
unsigned int RotateEffect::getObjectSize() { return sizeof(RotateEffect); } // 834800
// BF2.exe 0x0082FFD0
TypeDescriptor* RotateEffect::getClassType()
{
    // Table 0x0094BBE8: BF2.exe 0x00830050 create; BF2.exe 0x0082FF70 addInstance;
    // BF2.exe 0x0082FF80 removeInstance; BF2.exe 0x0082FF90 getInstanceCount.
    static ClassTypeDescriptor<RotateEffect, Effect> type("dice::meme::RotateEffect");
    return &type;
}
// BF2.exe 0x0082FFD0
TypeDescriptor* RotateEffect::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008708B0
TypeDescriptor* const registeredRotateEffectType = RotateEffect::getClassType();
}
// BF2.exe 0x0082FD40
bool RotateEffect::streamProperties(System* system, Stream* stream)
{
    if (!Effect::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_startAngle, "Start angle", nullptr)) return false;
    return stream->streamData(system, m_angleMultiplier, "Angle multiplyer", nullptr) != false;
}
// BF2.exe 0x0082FC10
bool RotateEffect::drawCharacter(System* system, int character, FontHandle font,
                                  int elementIndex, Quad* quad, RenderContext* context)
{
    float center[3];
    quadCenter(quad, center);
    float start = 0.0f, multiplier = 0.0f;
    if (m_startAngle) start = m_startAngle->getFloat(system);
    if (m_angleMultiplier) multiplier = m_angleMultiplier->getFloat(system);
    const float angle = bf2x87::store(bf2x87::add(
        bf2x87::mul(bf2x87::wide(multiplier), bf2x87::wide(context->field18)), bf2x87::wide(start)));
    rotateQuad(quad, center, angle);
    return Effect::drawCharacter(system, character, font, elementIndex, quad, context);
}
// BF2.exe 0x0082FCB0
bool RotateEffect::drawTexture(System* system, TextureHandle texture, Quad* quad, RenderContext* context)
{
    float center[3];
    quadCenter(quad, center);
    float start = 0.0f, multiplier = 0.0f;
    if (m_startAngle) start = m_startAngle->getFloat(system);
    if (m_angleMultiplier) multiplier = m_angleMultiplier->getFloat(system);
    const float angle = bf2x87::store(bf2x87::add(
        bf2x87::mul(bf2x87::wide(multiplier), bf2x87::wide(context->field18)), bf2x87::wide(start)));
    rotateQuad(quad, center, angle);
    return Effect::drawTexture(system, texture, quad, context);
}
#if defined(_M_IX86)
static_assert(sizeof(RotateEffect) == 12, "client RotateEffect storage");
#endif
} }
#endif
