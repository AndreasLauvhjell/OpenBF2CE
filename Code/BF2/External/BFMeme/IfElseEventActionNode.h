// Descriptor-attested class; source path and field names [INFERRED].
#ifndef BFMEME_IFELSEEVENTACTIONNODE_H
#define BFMEME_IFELSEEVENTACTIONNODE_H
#include "ActionNode.h"
#if !DEDICATED
namespace dice { namespace meme {
class Data;
class Event;
// Primary 0x0094C080 keeps ActionNode's virtual order and update hook.
class IfElseEventActionNode : public ActionNode
{
public:
    IfElseEventActionNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool dispatchEvent(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_variable;     // +0C, borrowed
    Action* m_elseAction; // +10, borrowed
    Event* m_event;       // +14, borrowed
};
} }
#endif
#endif
