// Individual source placement [INFERRED] beside the descriptor-attested menu classes.
#include "BfMenuEffects.h"
#if !DEDICATED
#include "../External/BFMeme/Data.h"
#include "../External/BFMeme/Stream.h"
#include "../External/BFMeme/TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x007C95F0: factory inlines construction, both links null.
CullVariableNode::CullVariableNode() : m_variable(nullptr), m_data(nullptr) {}
// BF2.exe 0x007C9630
TypeDescriptor* CullVariableNode::getClassType()
{
    // Descriptor 0x00936EA4; BF2.exe 0x007C95F0 create;
    // BF2.exe 0x007C95C0 addInstance; BF2.exe 0x007C95D0 removeInstance;
    // BF2.exe 0x007C95E0 getInstanceCount; size 0x008346F0.
    static ClassTypeDescriptor<CullVariableNode, Node> type("dice::meme::CullVariableNode");
    return &type;
}
// BF2.exe 0x007C9630
TypeDescriptor* CullVariableNode::getType() { return getClassType(); }
// BF2.exe 0x008346F0
unsigned int CullVariableNode::getObjectSize() { return sizeof(CullVariableNode); }
// BF2.exe 0x007C9500
void CullVariableNode::paint(System* system, const NodeState* state, const Rect* bounds,
                              const Rect* clip, RenderContext* context)
{
    if (m_variable && m_data) {
        Data* const data = m_data;
        const float variable = m_variable->getFloat(system);
        if (variable != data->getFloat(system)) return;
    }
    Node::paint(system, state, bounds, clip, context);
}
// BF2.exe 0x007C9560
bool CullVariableNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_variable, "Variable", nullptr)) return false;
    return stream->streamData(system, m_data, "Data", nullptr) != false;
}
// BF2.exe 0x007CA070: ColorEffect is constructed white before the null links.
BfMultiplyColorEffect::BfMultiplyColorEffect()
    : ColorEffect(1, 1, 1, 1), m_red(nullptr), m_green(nullptr), m_blue(nullptr), m_alpha(nullptr) {}
// BF2.exe 0x007CA2D0
TypeDescriptor* BfMultiplyColorEffect::getClassType()
{
    // Descriptor 0x009370E8; BF2.exe 0x007CA070 create;
    // BF2.exe 0x007CA0C0 addInstance; BF2.exe 0x007CA0D0 removeInstance;
    // BF2.exe 0x007CA0E0 getInstanceCount.
    static ClassTypeDescriptor<BfMultiplyColorEffect, ColorEffect> type("dice::meme::BfMultiplyColorEffect");
    return &type;
}
// BF2.exe 0x007CA2D0
TypeDescriptor* BfMultiplyColorEffect::getType() { return getClassType(); }
// BF2.exe 0x00830230
unsigned int BfMultiplyColorEffect::getObjectSize() { return sizeof(BfMultiplyColorEffect); }
// BF2.exe 0x007C9A30
bool BfMultiplyColorEffect::drawCharacter(System* system, int character, FontHandle font,
                                           int index, Quad* quad, RenderContext* context)
{
    m_color.r = m_red ? m_red->getFloat(system) : 1.0f;
    m_color.g = m_green ? m_green->getFloat(system) : 1.0f;
    m_color.b = m_blue ? m_blue->getFloat(system) : 1.0f;
    m_color.a = m_alpha ? m_alpha->getFloat(system) : 1.0f;
    colorQuad(quad, &m_color);
    multiplyColor(quad, &m_color);
    return Effect::drawCharacter(system, character, font, index, quad, context);
}
// BF2.exe 0x007C9AE0
bool BfMultiplyColorEffect::drawTexture(System* system, TextureHandle texture,
                                         Quad* quad, RenderContext* context)
{
    m_color.r = m_red ? m_red->getFloat(system) : 1.0f;
    m_color.g = m_green ? m_green->getFloat(system) : 1.0f;
    m_color.b = m_blue ? m_blue->getFloat(system) : 1.0f;
    m_color.a = m_alpha ? m_alpha->getFloat(system) : 1.0f;
    colorQuad(quad, &m_color);
    multiplyColor(quad, &m_color);
    return Effect::drawTexture(system, texture, quad, context);
}
// BF2.exe 0x007C9B80
bool BfMultiplyColorEffect::streamProperties(System* system, Stream* stream)
{
    if (!Object::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_red, "Red", nullptr)) return false;
    if (!stream->streamData(system, m_green, "Green", nullptr)) return false;
    if (!stream->streamData(system, m_blue, "Blue", nullptr)) return false;
    return stream->streamData(system, m_alpha, "Alpha", nullptr) != false;
}
// BF2.exe 0x007CA0F0
BfMultiplyColorEffect2::BfMultiplyColorEffect2() : ColorEffect(1, 1, 1, 1), m_alpha(nullptr) {}
// BF2.exe 0x007CA310
TypeDescriptor* BfMultiplyColorEffect2::getClassType()
{
    // Descriptor 0x00937108; BF2.exe 0x007CA0F0 create;
    // BF2.exe 0x007CA140 addInstance; BF2.exe 0x007CA150 removeInstance;
    // BF2.exe 0x007CA160 getInstanceCount.
    static ClassTypeDescriptor<BfMultiplyColorEffect2, ColorEffect> type("dice::meme::BfMultiplyColorEffect2");
    return &type;
}
// BF2.exe 0x007CA310
TypeDescriptor* BfMultiplyColorEffect2::getType() { return getClassType(); }
// BF2.exe 0x008342C0
unsigned int BfMultiplyColorEffect2::getObjectSize() { return sizeof(BfMultiplyColorEffect2); }
// BF2.exe 0x007C9C10
bool BfMultiplyColorEffect2::drawCharacter(System* system, int character, FontHandle font,
                                            int index, Quad* quad, RenderContext* context)
{
    if (m_alpha) m_color.a = m_alpha->getFloat(system);
    multiplyColor(quad, &m_color);
    return Effect::drawCharacter(system, character, font, index, quad, context);
}
// BF2.exe 0x007C9C60
bool BfMultiplyColorEffect2::drawTexture(System* system, TextureHandle texture,
                                          Quad* quad, RenderContext* context)
{
    if (m_alpha) m_color.a = m_alpha->getFloat(system);
    multiplyColor(quad, &m_color);
    return Effect::drawTexture(system, texture, quad, context);
}
// BF2.exe 0x007C9CB0
bool BfMultiplyColorEffect2::streamProperties(System* system, Stream* stream)
{
    if (!Object::streamProperties(system, stream)) return false;
    return stream->streamData(system, m_alpha, "Alpha", nullptr) != false;
}
namespace {
// BF2.exe 0x0086B5D0
TypeDescriptor* const registeredCullVariableNodeType = CullVariableNode::getClassType();
// BF2.exe 0x0086B650
TypeDescriptor* const registeredBfMultiplyColorEffectType = BfMultiplyColorEffect::getClassType();
// BF2.exe 0x0086B6A0
TypeDescriptor* const registeredBfMultiplyColorEffect2Type = BfMultiplyColorEffect2::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(CullVariableNode) == 16, "client CullVariableNode storage");
static_assert(sizeof(BfMultiplyColorEffect) == 36, "client BfMultiplyColorEffect storage");
static_assert(sizeof(BfMultiplyColorEffect2) == 24, "client BfMultiplyColorEffect2 storage");
#endif
} }
#endif
