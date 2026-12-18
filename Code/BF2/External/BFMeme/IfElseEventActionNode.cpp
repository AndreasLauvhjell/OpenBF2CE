// Path [INFERRED] beside the BFMeme ActionNode family.
#include "IfElseEventActionNode.h"
#if !DEDICATED
#include "Action.h"
#include "Data.h"
#include "Event.h"
#include "Stream.h"
#include "TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x00831080
IfElseEventActionNode::IfElseEventActionNode()
    : m_variable(nullptr), m_elseAction(nullptr), m_event(nullptr) {}
unsigned int IfElseEventActionNode::getObjectSize() { return sizeof(IfElseEventActionNode); } // 8342C0
// BF2.exe 0x00831250
TypeDescriptor* IfElseEventActionNode::getClassType()
{
    // Descriptor 0x0094BED4; BF2.exe 0x00831080 create;
    // BF2.exe 0x00830EC0 addInstance; BF2.exe 0x00830ED0 removeInstance;
    // BF2.exe 0x00830EE0 getInstanceCount; base BF2.exe 0x00831210.
    static ClassTypeDescriptor<IfElseEventActionNode, ActionNode> type("dice::meme::IfElseEventActionNode");
    return &type;
}
// BF2.exe 0x00831250
TypeDescriptor* IfElseEventActionNode::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008709C0
TypeDescriptor* const registeredIfElseEventActionNodeType = IfElseEventActionNode::getClassType();
}
// BF2.exe 0x00830850
bool IfElseEventActionNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamAction(system, m_action, "Action", nullptr)) return false;
    if (!stream->streamData(system, m_variable, "Variable", nullptr)) return false;
    if (!stream->streamAction(system, m_elseAction, "Else Action", nullptr)) return false;
    return stream->streamEvent(system, m_event, "Event", nullptr) != false;
}
// BF2.exe 0x008308E0; event predicate's null wrapper is BF2.exe 0x0083AE70.
bool IfElseEventActionNode::dispatchEvent(System* system, const Rect* bounds,
                                          const NodeState* state, const NodeInputEvent* input)
{
    if (!m_event || !m_event->matches(system, input)) return false;
    if (!m_variable && m_action) return m_action->execute(system, bounds, state, input);
    // Retail dereferences a null variable when the main action is also absent.
    if (m_variable->getFloat(system) == 0.0f)
    {
        if (m_elseAction) return m_elseAction->execute(system, bounds, state, input);
    }
    else if (m_action) return m_action->execute(system, bounds, state, input);
    return false;
}
#if defined(_M_IX86)
static_assert(sizeof(IfElseEventActionNode) == 24, "client IfElseEventActionNode storage");
#endif
} }
#endif
