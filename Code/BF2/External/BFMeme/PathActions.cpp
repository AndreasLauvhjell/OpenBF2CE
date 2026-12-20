// [INFERRED] source placement beside PathNode; BF2.exe tables 94CA78/94CAC0/94CB08.
#include "PathActions.h"
#if !DEDICATED
#include "PathNode.h"
#include "Stream.h"
#include "TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x00832100; factories 832140/832180/8321B0 supply null pointers.
SetPathAction::SetPathAction(Node* path, Node* destination)
    : m_path(path), m_destination(destination), m_inTime(1.0f), m_outTime(1.0f),
      m_inWait(0.0f), m_outWait(0.0f), m_outgoingFirst(false) {}
// BF2.exe 0x007CE1E0, shared 20h size body.
unsigned int SetPathAction::getObjectSize() { return sizeof(SetPathAction); }
// BF2.exe 0x008320C0; descriptor 94C97C, parent Action.
TypeDescriptor* SetPathAction::getClassType()
{
    // BF2.exe 0x00831E00 addInstance; BF2.exe 0x00831E10 removeInstance;
    // BF2.exe 0x00831E20 getInstanceCount.
    static ClassTypeDescriptor<SetPathAction, Action> type("dice::meme::SetPathAction");
    return &type;
}
// BF2.exe 0x00832040; descriptor 94C99C, parent SetPathAction (8320C0).
TypeDescriptor* PushPathAction::getClassType()
{
    // BF2.exe 0x00831E30 addInstance; BF2.exe 0x00831E40 removeInstance;
    // BF2.exe 0x00831E50 getInstanceCount.
    static ClassTypeDescriptor<PushPathAction, SetPathAction> type("dice::meme::PushPathAction");
    return &type;
}
// BF2.exe 0x00832080; descriptor 94C9BC, also parent SetPathAction.
TypeDescriptor* PopPathAction::getClassType()
{
    // BF2.exe 0x00831E60 addInstance; BF2.exe 0x00831E70 removeInstance;
    // BF2.exe 0x00831E80 getInstanceCount.
    static ClassTypeDescriptor<PopPathAction, SetPathAction> type("dice::meme::PopPathAction");
    return &type;
}
TypeDescriptor* SetPathAction::getType() { return getClassType(); }
TypeDescriptor* PushPathAction::getType() { return getClassType(); }
TypeDescriptor* PopPathAction::getType() { return getClassType(); }
namespace {
TypeDescriptor* const registeredSetPathAction = SetPathAction::getClassType();
TypeDescriptor* const registeredPushPathAction = PushPathAction::getClassType();
TypeDescriptor* const registeredPopPathAction = PopPathAction::getClassType();
}
// BF2.exe 0x00831BA0.
bool SetPathAction::streamProperties(System* system, Stream* stream)
{
    if (!Action::streamProperties(system, stream)) return false;
    if (!stream->streamNode(system, m_path, "Path node", PathNode::getClassType())) return false;
    if (!stream->streamNode(system, m_destination, "Destination node", NameNode::getClassType())) return false;
    if (!stream->streamFloat(&m_inTime, "In time")) return false;
    if (!stream->streamFloat(&m_outTime, "Out time")) return false;
    if (!stream->streamFloat(&m_inWait, "In wait time")) return false;
    if (!stream->streamFloat(&m_outWait, "Out wait time")) return false;
    return stream->streamBool(&m_outgoingFirst, "Paint outnode over innode") != false;
}
// BF2.exe 0x00831C70. Calls Action's base, not SetPathAction's streamer.
bool PushPathAction::streamProperties(System* system, Stream* stream)
{
    if (!Action::streamProperties(system, stream)) return false;
    if (!stream->streamNode(system, m_path, "Stack path node", StackPathNode::getClassType())) return false;
    if (!stream->streamNode(system, m_destination, "Destination node", NameNode::getClassType())) return false;
    if (!stream->streamFloat(&m_inTime, "In time")) return false;
    if (!stream->streamFloat(&m_outTime, "Out time")) return false;
    if (!stream->streamFloat(&m_inWait, "In wait time")) return false;
    if (!stream->streamFloat(&m_outWait, "Out wait time")) return false;
    return stream->streamBool(&m_outgoingFirst, "Paint outnode over innode") != false;
}
// BF2.exe 0x00831D40. Destination +08 is deliberately not streamed.
bool PopPathAction::streamProperties(System* system, Stream* stream)
{
    if (!Action::streamProperties(system, stream)) return false;
    if (!stream->streamNode(system, m_path, "Stack path node", StackPathNode::getClassType())) return false;
    if (!stream->streamFloat(&m_inTime, "In time")) return false;
    if (!stream->streamFloat(&m_outTime, "Out time")) return false;
    if (!stream->streamFloat(&m_inWait, "In wait time")) return false;
    if (!stream->streamFloat(&m_outWait, "Out wait time")) return false;
    return stream->streamBool(&m_outgoingFirst, "Paint outnode over innode") != false;
}
// BF2.exe 0x00831E90.
PathNode* __fastcall castPathNode(Node* node)
{
    if (!node) return nullptr;
    TypeDescriptor* desired = PathNode::getClassType();
    for (TypeDescriptor* type = node->getType(); type; type = type->getBaseType())
        if (type == desired) return static_cast<PathNode*>(node);
    return nullptr;
}
// BF2.exe 0x00831ED0.
NameNode* __fastcall castNameNode(Node* node)
{
    if (!node) return nullptr;
    TypeDescriptor* desired = NameNode::getClassType();
    for (TypeDescriptor* type = node->getType(); type; type = type->getBaseType())
        if (type == desired) return static_cast<NameNode*>(node);
    return nullptr;
}
// BF2.exe 0x00831F10.
StackPathNode* __fastcall castStackPathNode(Node* node)
{
    if (!node) return nullptr;
    TypeDescriptor* desired = StackPathNode::getClassType();
    for (TypeDescriptor* type = node->getType(); type; type = type->getBaseType())
        if (type == desired) return static_cast<StackPathNode*>(node);
    return nullptr;
}
// BF2.exe 0x00831F50. Action result is false even when the path changes.
bool SetPathAction::execute(System*, const Rect*, const NodeState*, const NodeInputEvent*)
{
    if (m_path) {
        if (PathNode* path = castPathNode(m_path)) {
            Node* destination = m_destination ? castNameNode(m_destination) : nullptr;
            changeNodePath(path, destination, m_inTime, m_outTime, m_inWait, m_outWait, m_outgoingFirst);
        }
    }
    return false;
}
// BF2.exe 0x00831FA0.
bool PushPathAction::execute(System* system, const Rect*, const NodeState*, const NodeInputEvent*)
{
    if (m_path) {
        if (StackPathNode* path = castStackPathNode(m_path)) {
            Node* destination = m_destination ? castNameNode(m_destination) : nullptr;
            path->pushPath(system, destination, m_inTime, m_outTime, m_inWait, m_outWait, m_outgoingFirst);
        }
    }
    return false;
}
// BF2.exe 0x00832000. Always pops one; ignores the node's answer.
bool PopPathAction::execute(System*, const Rect*, const NodeState*, const NodeInputEvent*)
{
    if (m_path) {
        if (StackPathNode* path = castStackPathNode(m_path))
            path->popPath(m_inTime, m_outTime, m_inWait, m_outWait, m_outgoingFirst, 1);
    }
    return false;
}
#if defined(_M_IX86)
static_assert(sizeof(SetPathAction) == 0x20, "client SetPathAction");
static_assert(sizeof(PushPathAction) == 0x20, "client PushPathAction");
static_assert(sizeof(PopPathAction) == 0x20, "client PopPathAction");
#endif
} }
#endif
