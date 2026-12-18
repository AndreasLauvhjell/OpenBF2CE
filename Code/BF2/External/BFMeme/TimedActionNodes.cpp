#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme ActionNode family.
#include "TimedActionNodes.h"
#if !DEDICATED
#include "Action.h"
#include "Data.h"
#include "Event.h"
#include "Stream.h"
#include "System.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x008310C0: factory calls ActionNode and initializes both timer fields.
TimeoutActionNode::TimeoutActionNode() : m_elapsed(0.0f), m_timeout(30.0f) {}
// BF2.exe 0x00831110: factory leaves the byte field's padding untouched.
CullActionNode::CullActionNode() : m_eventType(1), m_eventData(1) {}
// BF2.exe 0x00831030; BF2.exe 0x00831150 inlines the same construction.
CullEventActionNode::CullEventActionNode() : m_event(nullptr) {}
// BF2.exe 0x008311D0
CullVariableAndEventActionNode::CullVariableAndEventActionNode()
    : m_variable(nullptr), m_event(nullptr) {}
// BF2.exe 0x00831410
CullEventTimeoutActionNode::CullEventTimeoutActionNode() : m_elapsed(0.0f), m_timeout(30.0f) {}

// BF2.exe 0x00831290; descriptor 0x0094BEF4.
TypeDescriptor* TimeoutActionNode::getClassType()
{
    // BF2.exe 0x008310C0 create; BF2.exe 0x00830EF0 addInstance;
    // BF2.exe 0x00830F00 removeInstance; BF2.exe 0x00830F10 getInstanceCount.
    static ClassTypeDescriptor<TimeoutActionNode, ActionNode> type("dice::meme::TimeoutActionNode");
    return &type;
}
// BF2.exe 0x00831290
TypeDescriptor* TimeoutActionNode::getType() { return getClassType(); }
// BF2.exe 0x00828D50
unsigned int TimeoutActionNode::getObjectSize() { return sizeof(TimeoutActionNode); }
// BF2.exe 0x008312D0; descriptor 0x0094BF14.
TypeDescriptor* CullActionNode::getClassType()
{
    // BF2.exe 0x00831110 create; BF2.exe 0x00830F20 addInstance;
    // BF2.exe 0x00830F30 removeInstance; BF2.exe 0x00830F40 getInstanceCount.
    static ClassTypeDescriptor<CullActionNode, ActionNode> type("dice::meme::CullActionNode");
    return &type;
}
// BF2.exe 0x008312D0
TypeDescriptor* CullActionNode::getType() { return getClassType(); }
// BF2.exe 0x00828D50
unsigned int CullActionNode::getObjectSize() { return sizeof(CullActionNode); }
// BF2.exe 0x00831310; descriptor 0x0094BF34.
TypeDescriptor* CullEventActionNode::getClassType()
{
    // BF2.exe 0x00831150 create; BF2.exe 0x00830F50 addInstance;
    // BF2.exe 0x00830F60 removeInstance; BF2.exe 0x00830F70 getInstanceCount.
    static ClassTypeDescriptor<CullEventActionNode, ActionNode> type("dice::meme::CullEventActionNode");
    return &type;
}
// BF2.exe 0x00831310
TypeDescriptor* CullEventActionNode::getType() { return getClassType(); }
// BF2.exe 0x008346F0
unsigned int CullEventActionNode::getObjectSize() { return sizeof(CullEventActionNode); }
// BF2.exe 0x00831390; descriptor 0x0094BF74: the base is ActionNode.
TypeDescriptor* CullVariableAndEventActionNode::getClassType()
{
    // BF2.exe 0x008311D0 create; BF2.exe 0x00830FB0 addInstance;
    // BF2.exe 0x00830FC0 removeInstance; BF2.exe 0x00830FD0 getInstanceCount.
    static ClassTypeDescriptor<CullVariableAndEventActionNode, ActionNode>
        type("dice::meme::CullVariableAndEventActionNode");
    return &type;
}
// BF2.exe 0x00831390
TypeDescriptor* CullVariableAndEventActionNode::getType() { return getClassType(); }
// BF2.exe 0x00828D50
unsigned int CullVariableAndEventActionNode::getObjectSize() { return sizeof(CullVariableAndEventActionNode); }
// BF2.exe 0x008313D0; descriptor 0x0094BF94.
TypeDescriptor* CullEventTimeoutActionNode::getClassType()
{
    // BF2.exe 0x00831410 create; BF2.exe 0x00830FE0 addInstance;
    // BF2.exe 0x00830FF0 removeInstance; BF2.exe 0x00831000 getInstanceCount.
    static ClassTypeDescriptor<CullEventTimeoutActionNode, CullEventActionNode>
        type("dice::meme::CullEventTimeoutActionNode");
    return &type;
}
// BF2.exe 0x008313D0
TypeDescriptor* CullEventTimeoutActionNode::getType() { return getClassType(); }
// BF2.exe 0x008342C0
unsigned int CullEventTimeoutActionNode::getObjectSize() { return sizeof(CullEventTimeoutActionNode); }
namespace {
// BF2.exe 0x00870A10, BF2.exe 0x00870A60, BF2.exe 0x00870AB0,
// BF2.exe 0x00870B50, BF2.exe 0x00870BA0: eager discovery shares the lazy descriptors.
TypeDescriptor* const registeredTimeoutActionNodeType = TimeoutActionNode::getClassType();
TypeDescriptor* const registeredCullActionNodeType = CullActionNode::getClassType();
TypeDescriptor* const registeredCullEventActionNodeType = CullEventActionNode::getClassType();
TypeDescriptor* const registeredCullVariableAndEventActionNodeType = CullVariableAndEventActionNode::getClassType();
TypeDescriptor* const registeredCullEventTimeoutActionNodeType = CullEventTimeoutActionNode::getClassType();
}

// BF2.exe 0x00830990
bool TimeoutActionNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamAction(system, m_action, "Action", nullptr)) return false;
    return stream->streamFloat(&m_timeout, "Timeout time") != false;
}
// BF2.exe 0x007960B0, primary 0x0094C468+0x6C.
bool TimeoutActionNode::dispatchEvent(System*, const Rect*, const NodeState*, const NodeInputEvent*)
{ return false; }
// BF2.exe 0x008309F0
bool TimeoutActionNode::updateSelf(System* system, const NodeState* state, const Rect* bounds, float delta)
{
    const auto elapsed = bf2x87::add(bf2x87::wide(delta), bf2x87::wide(m_elapsed));
    m_elapsed = bf2x87::store(elapsed);
    if (elapsed >= bf2x87::wide(m_timeout))
    {
        m_elapsed = 0.0f;
        NodeInputEvent event{};
        if (m_action) m_action->execute(system, bounds, state, &event);
    }
    return true;
}
// BF2.exe 0x00830A50
bool CullActionNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamAction(system, m_action, "Action", nullptr)) return false;
    if (!stream->streamUByte(&m_eventType, "Event type (OBS; DO NOT USE!, OLD CLASS)")) return false;
    return stream->streamInt(&m_eventData, "Event data(OBS; DO NOT USE!, OLD CLASS)") != false;
}
// BF2.exe 0x00830AC0
bool CullActionNode::visit0x34(System* system, Stream* stream)
{
    if (!Object::visit0x34(system, stream)) return false;
    systemPrintf(system, "Meme: DEPRECATED: CullActionNode\r\n");
    return true;
}
// BF2.exe 0x00830AF0
bool CullActionNode::dispatchEvent(System* system, const Rect* bounds, const NodeState* state,
                                  const NodeInputEvent* event)
{
    if (!m_action) return false;
    if (static_cast<unsigned char>(event->type) != m_eventType) return false;
    if (bf2x87::toIntTruncate(bf2x87::wideExact(event->first)) != m_eventData) return false;
    return m_action->execute(system, bounds, state, event);
}
// BF2.exe 0x00830B50
bool CullEventActionNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamAction(system, m_action, "Action", nullptr)) return false;
    return stream->streamEvent(system, m_event, "Event", nullptr) != false;
}
// BF2.exe 0x00830BB0; null event wrapper BF2.exe 0x0083AE70.
bool CullEventActionNode::dispatchEvent(System* system, const Rect* bounds, const NodeState* state,
                                       const NodeInputEvent* event)
{
    if (!m_action) return false;
    if (!m_event || !m_event->matches(system, event)) return false;
    return m_action->execute(system, bounds, state, event);
}
// BF2.exe 0x00830CC0
bool CullVariableAndEventActionNode::streamProperties(System* system, Stream* stream)
{
    if (!Node::streamProperties(system, stream)) return false;
    if (!stream->streamAction(system, m_action, "Action", nullptr)) return false;
    if (!stream->streamData(system, m_variable, "Variable", nullptr)) return false;
    return stream->streamEvent(system, m_event, "Event", nullptr) != false;
}
// BF2.exe 0x00830D30
bool CullVariableAndEventActionNode::dispatchEvent(System* system, const Rect* bounds, const NodeState* state,
                                                  const NodeInputEvent* event)
{
    if (!m_action) return false;
    if (m_variable && m_variable->getFloat(system) == 0.0f) return false;
    if (!m_event || !m_event->matches(system, event)) return false;
    return m_action->execute(system, bounds, state, event);
}
// BF2.exe 0x00830DA0
bool CullEventTimeoutActionNode::streamProperties(System* system, Stream* stream)
{
    if (!CullEventActionNode::streamProperties(system, stream)) return false;
    return stream->streamFloat(&m_timeout, "Timeout time") != false;
}
// BF2.exe 0x00830DE0
bool CullEventTimeoutActionNode::dispatchEvent(System* system, const Rect*, const NodeState*, const NodeInputEvent* event)
{
    if (m_event && m_event->matches(system, event)) m_elapsed = 0.0f;
    return false;
}
// BF2.exe 0x00830E10
bool CullEventTimeoutActionNode::updateSelf(System* system, const NodeState* state, const Rect* bounds, float delta)
{
    if (!ActionNode::updateSelf(system, state, bounds, delta)) return false;
    const auto elapsed = bf2x87::add(bf2x87::wide(delta), bf2x87::wide(m_elapsed));
    m_elapsed = bf2x87::store(elapsed);
    if (elapsed >= bf2x87::wide(m_timeout))
    {
        Action* const action = m_action;
        m_elapsed = 0.0f;
        NodeInputEvent event{};
        action->execute(system, bounds, state, &event); // Retail has no action guard here.
    }
    return true;
}
#if defined(_M_IX86)
static_assert(sizeof(TimeoutActionNode) == 20, "client TimeoutActionNode storage");
static_assert(sizeof(CullActionNode) == 20, "client CullActionNode storage");
static_assert(sizeof(CullEventActionNode) == 16, "client CullEventActionNode storage");
static_assert(sizeof(CullVariableAndEventActionNode) == 20, "client CullVariableAndEventActionNode storage");
static_assert(sizeof(CullEventTimeoutActionNode) == 24, "client CullEventTimeoutActionNode storage");
#endif
} }
#endif
