#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme Effect family.
#include "RotateAroundCoordinateEffect.h"
#if !DEDICATED
#include "Data.h"
#include "Node.h"
#include "Quad.h"
#include "Stream.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x00830070
RotateAroundCoordinateEffect::RotateAroundCoordinateEffect() : m_x(nullptr), m_y(nullptr) {}
unsigned int RotateAroundCoordinateEffect::getObjectSize() { return sizeof(RotateAroundCoordinateEffect); } // 828D50
// BF2.exe 0x00830010
TypeDescriptor* RotateAroundCoordinateEffect::getClassType()
{
    // Table 0x0094BC08: BF2.exe 0x00830070 create; BF2.exe 0x0082FFA0 addInstance;
    // BF2.exe 0x0082FFB0 removeInstance; BF2.exe 0x0082FFC0 getInstanceCount.
    static ClassTypeDescriptor<RotateAroundCoordinateEffect, RotateEffect> type("dice::meme::RotateAroundCoordinateEffect");
    return &type;
}
// BF2.exe 0x00830010
TypeDescriptor* RotateAroundCoordinateEffect::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008708F0
TypeDescriptor* const registeredRotateAroundCoordinateEffectType = RotateAroundCoordinateEffect::getClassType();
}
// BF2.exe 0x0082FF00
bool RotateAroundCoordinateEffect::streamProperties(System* system, Stream* stream)
{
    if (!RotateEffect::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_x, "X", nullptr)) return false;
    return stream->streamData(system, m_y, "Y", nullptr) != false;
}
// BF2.exe 0x0082FDA0
bool RotateAroundCoordinateEffect::drawCharacter(System* system, int character, FontHandle font,
                                                  int elementIndex, Quad* quad, RenderContext* context)
{
    float start = 0.0f, multiplier = 0.0f;
    if (m_startAngle) start = m_startAngle->getFloat(system);
    if (m_angleMultiplier) multiplier = m_angleMultiplier->getFloat(system);
    float center[2] = {0.0f, 0.0f};
    if (m_x) center[0] = m_x->getFloat(system);
    if (m_y) center[1] = m_y->getFloat(system);
    const float angle = bf2x87::store(bf2x87::add(
        bf2x87::mul(bf2x87::wide(multiplier), bf2x87::wide(context->field18)), bf2x87::wide(start)));
    rotateQuad(quad, center, angle);
    return Effect::drawCharacter(system, character, font, elementIndex, quad, context);
}
// BF2.exe 0x0082FE50
bool RotateAroundCoordinateEffect::drawTexture(System* system, TextureHandle texture,
                                               Quad* quad, RenderContext* context)
{
    float start = 0.0f, multiplier = 0.0f;
    if (m_startAngle) start = m_startAngle->getFloat(system);
    if (m_angleMultiplier) multiplier = m_angleMultiplier->getFloat(system);
    float center[2] = {0.0f, 0.0f};
    if (m_x) center[0] = m_x->getFloat(system);
    if (m_y) center[1] = m_y->getFloat(system);
    const float angle = bf2x87::store(bf2x87::add(
        bf2x87::mul(bf2x87::wide(multiplier), bf2x87::wide(context->field18)), bf2x87::wide(start)));
    rotateQuad(quad, center, angle);
    return Effect::drawTexture(system, texture, quad, context);
}
#if defined(_M_IX86)
static_assert(sizeof(RotateAroundCoordinateEffect) == 20, "client RotateAroundCoordinateEffect storage");
#endif
} }
#endif
