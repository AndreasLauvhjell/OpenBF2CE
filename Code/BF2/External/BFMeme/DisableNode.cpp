#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme node family.
#include "DisableNode.h"
#if !DEDICATED
#include "Data.h"
#include "NodeState.h"
#include "Stream.h"
#include "TypeDescriptor.h"
#include "../../Math/PortableX87.h"
namespace dice { namespace meme {
// BF2.exe 0x0082FB90
DisableNode::DisableNode() : m_disableData(nullptr), m_enabled(true), m_state{1.0f, 1.0f} {}
unsigned int DisableNode::getObjectSize() { return sizeof(DisableNode); } // 8342C0
// BF2.exe 0x005ECD40
NodeState* DisableNode::getState() { return &m_state; }
// BF2.exe 0x0082FBD0
TypeDescriptor* DisableNode::getClassType()
{
    // Table 0x0094BAC8: BF2.exe 0x0082FB90 create; BF2.exe 0x0082FB60 addInstance;
    // BF2.exe 0x0082FB70 removeInstance; BF2.exe 0x0082FB80 getInstanceCount.
    static ClassTypeDescriptor<DisableNode, Node> type("dice::meme::DisableNode");
    return &type;
}
// BF2.exe 0x0082FBD0
TypeDescriptor* DisableNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00870870
TypeDescriptor* const registeredDisableNodeType = DisableNode::getClassType();
}
// BF2.exe 0x0082FAC0
bool DisableNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    return stream->streamData(system, m_disableData, "Disable data", nullptr) != false;
}
// BF2.exe 0x0082FB00
bool DisableNode::visit0x34(System* system, Stream* stream)
{
    if (!Node::visit0x34(system, stream)) return false;
    m_enabled = !m_disableData || m_disableData->getFloat(system) != 0.0f;
    return true;
}
// BF2.exe 0x0082F890
void DisableNode::visitChildren(System* system, NodeState*, const Rect* bounds, NodeVisitor* visitor)
{
    if (m_enabled == true || visitor->getMode() == 0)
        visitor->visit(system, m_next, bounds, &m_state);
}
// BF2.exe 0x0082F8D0
void DisableNode::paint(System* system, const NodeState*, const Rect* bounds,
                        const Rect* clip, RenderContext* context)
{
    if (context->effect)
    {
        RenderContext nested{context, nullptr, context->field08, context->field0c,
                             context->field10, bf2x87::store(bf2x87::decoded(m_state.current)), 1.0f};
        // BF2.exe 0x00838F40 spills each decoded value before comparing them.
        const float current = bf2x87::store(bf2x87::decoded(m_state.current));
        const float target = bf2x87::store(bf2x87::decoded(m_state.target));
        nested.field10 = target < current ? -3.0f : target > current ? 3.0f : 0.0f;
        Node::paint(system, &m_state, bounds, clip, &nested);
    }
    else Node::paint(system, &m_state, bounds, clip, context);
}
// BF2.exe 0x0082F980
bool DisableNode::update(System* system, const NodeState* state, const Rect* bounds, float delta)
{
    if (m_disableData)
    {
        if (m_enabled)
        {
            if (m_disableData->getFloat(system) == 0.0f) m_enabled = false;
            else if (!m_enabled)
            {
                if (m_disableData->getFloat(system) != 0.0f) m_enabled = true;
            }
        }
        else if (m_disableData->getFloat(system) != 0.0f) m_enabled = true;
    }
    else if (!m_enabled) m_enabled = true;
    const bool inside = state->target < 0.0f;
    const bool enabled = m_enabled && !(bf2x87::decoded(state->target) < bf2x87::wide(1.0f));
    updateNodeState(&m_state, system, m_next, this, bounds, delta, inside, enabled);
    return Node::update(system, &m_state, bounds, delta);
}
#if defined(_M_IX86)
static_assert(sizeof(DisableNode) == 24, "client DisableNode storage");
#endif
} }
#endif
