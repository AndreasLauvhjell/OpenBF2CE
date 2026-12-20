// Descriptor-attested path actions. Source placement and member names are [INFERRED].
#ifndef BFMEME_PATHACTIONS_H
#define BFMEME_PATHACTIONS_H
#include "Action.h"
#if !DEDICATED
namespace dice { namespace meme {
class Node;
class SetPathAction : public Action
{
public:
    SetPathAction(Node* path = nullptr, Node* destination = nullptr);
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool execute(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    Node* m_path;                       // retail +04, borrowed
    Node* m_destination;                // retail +08, borrowed
    float m_inTime, m_outTime;          // retail +0C/+10
    float m_inWait, m_outWait;          // retail +14/+18
    bool m_outgoingFirst;               // retail +1C
};
class PushPathAction : public SetPathAction
{
public:
    TypeDescriptor* getType() override;
    bool streamProperties(System*, Stream*) override;
    bool execute(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
};
class PopPathAction : public SetPathAction
{
public:
    TypeDescriptor* getType() override;
    bool streamProperties(System*, Stream*) override;
    bool execute(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
