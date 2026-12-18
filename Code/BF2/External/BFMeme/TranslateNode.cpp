#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme Node family.
#include "TranslateNode.h"
#include "Quad.h"
#if !DEDICATED
#include "Data.h"
#include "NodeState.h"
#include "Style.h"
#include "Stream.h"
#include "System.h"
#include "TypeDescriptor.h"
#include "../../Math/PortableX87.h"
namespace dice { namespace meme {
// BF2.exe 0x00833590
TranslateNode::TranslateNode() : m_x(nullptr), m_y(nullptr), m_state{1.0f, 1.0f} {}
// BF2.exe 0x008342C0
unsigned int TranslateNode::getObjectSize() { return sizeof(TranslateNode); }
// BF2.exe 0x005ECD40
NodeState* TranslateNode::getState() { return &m_state; }
// BF2.exe 0x00833470
bool TranslateNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_x, "X", nullptr)) return false;
    return stream->streamData(system, m_y, "Y", nullptr) != false;
}
// BF2.exe 0x00833250
void TranslateNode::paint(System* system, const NodeState*, const Rect* bounds,
                          const Rect* clip, RenderContext* context)
{
    using namespace bf2x87;
    Rect translated = *bounds;
    const float x = m_x ? m_x->getFloat(system) : 0.0f;
    const Real y = m_y ? wide(m_y->getFloat(system)) : wide(0.0f);
    translated.x = store(add(wide(translated.x), wide(x)));
    translated.y = store(add(wide(translated.y), y));
    if (context->effect)
    {
        RenderContext child = {context, nullptr, context->field08, context->field0c,
            context->field10, store(decoded(m_state.current)), 1.0f};
        // BF2.exe 0x00838F40: decode current, then target, before comparing.
        const float current = store(decoded(m_state.current));
        const float target = store(decoded(m_state.target));
        child.field10 = target < current ? -3.0f : target > current ? 3.0f : 0.0f;
        Node::paint(system, &m_state, &translated, clip, &child);
    }
    else Node::paint(system, &m_state, &translated, clip, context);
}
// BF2.exe 0x00833360
bool TranslateNode::update(System* system, const NodeState* state, const Rect* bounds, float delta)
{
    using namespace bf2x87;
    Rect translated = *bounds;
    const float x = m_x ? m_x->getFloat(system) : 0.0f;
    const Real y = m_y ? wide(m_y->getFloat(system)) : wide(0.0f);
    translated.x = store(add(wide(translated.x), wide(x)));
    translated.y = store(add(wide(translated.y), y));
    bool inside = false;
    if (state->target < 0.0f)
    {
        // BF2.exe 0x007C1B60 receives the original bounds, before translation.
        const float* pointer = system->getPointerPosition();
        inside = pointInRectangle(pointer, bounds); // BF2.exe 0x008333F1
    }
    const bool enabled = !(decoded(state->target) < wide(1.0f));
    updateNodeState(&m_state, system, m_next, this, &translated, delta, inside, enabled);
    return Node::update(system, &m_state, &translated, delta);
}
// BF2.exe 0x00833500
void TranslateNode::visitChildren(System* system, NodeState*, const Rect* bounds, NodeVisitor* visitor)
{
    using namespace bf2x87;
    Rect translated = *bounds;
    const float x = m_x ? m_x->getFloat(system) : 0.0f;
    const Real y = m_y ? wide(m_y->getFloat(system)) : wide(0.0f);
    translated.x = store(add(wide(translated.x), wide(x)));
    translated.y = store(add(wide(translated.y), y));
    visitor->visit(system, m_next, &translated, &m_state);
}
// BF2.exe 0x00833DE0
void ClipNode::paint(System* system, const NodeState* state, const Rect* bounds,
                     const Rect*, RenderContext* context)
{
    if (m_next) m_next->paint(system, state, bounds, bounds, context);
}
// BF2.exe 0x00834A10
unsigned int ClipNode::getObjectSize() { return sizeof(ClipNode); }
// BF2.exe 0x008335D0
TypeDescriptor* TranslateNode::getClassType()
{
    // BF2.exe 0x00833590 create; BF2.exe 0x008334D0 addInstance;
    // BF2.exe 0x008334E0 removeInstance; BF2.exe 0x008334F0 getInstanceCount.
    static ClassTypeDescriptor<TranslateNode, Node> type("dice::meme::TranslateNode");
    return &type;
}
// BF2.exe 0x008335D0
TypeDescriptor* TranslateNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008710B0
TypeDescriptor* const registeredTranslateNodeType = TranslateNode::getClassType();
}
// BF2.exe 0x00833E40
TypeDescriptor* ClipNode::getClassType()
{
    // BF2.exe 0x00833E80 create; BF2.exe 0x00833E10 addInstance;
    // BF2.exe 0x00833E20 removeInstance; BF2.exe 0x00833E30 getInstanceCount.
    static ClassTypeDescriptor<ClipNode, Node> type("dice::meme::ClipNode");
    return &type;
}
// BF2.exe 0x00833E40
TypeDescriptor* ClipNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00871130
TypeDescriptor* const registeredClipNodeType = ClipNode::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(TranslateNode) == 24, "client TranslateNode storage");
static_assert(sizeof(ClipNode) == 8, "client ClipNode storage");
#endif
} }
#endif

