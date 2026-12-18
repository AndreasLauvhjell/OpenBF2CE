// Path and member names [INFERRED] beside the descriptor-attested ActionNode family.
#ifndef BFMEME_TIMEDACTIONNODES_H
#define BFMEME_TIMEDACTIONNODES_H
#include "ActionNode.h"
#if !DEDICATED
namespace dice { namespace meme {
class Data;
class Event;

class TimeoutActionNode : public ActionNode
{
public:
    TimeoutActionNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool updateSelf(System*, const NodeState*, const Rect*, float) override;
    bool dispatchEvent(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    float m_elapsed, m_timeout; // retail +0C/+10
};

class CullActionNode : public ActionNode
{
public:
    CullActionNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool visit0x34(System*, Stream*) override;
    bool dispatchEvent(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    unsigned char m_eventType; // retail +0C; following padding is untouched
    int m_eventData;           // retail +10
};

class CullEventActionNode : public ActionNode
{
public:
    CullEventActionNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool dispatchEvent(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    Event* m_event; // retail +0C, borrowed
};

class CullVariableAndEventActionNode : public ActionNode
{
public:
    CullVariableAndEventActionNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool dispatchEvent(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_variable; // retail +0C, borrowed
    Event* m_event;   // retail +10, borrowed
};

class CullEventTimeoutActionNode : public CullEventActionNode
{
public:
    CullEventTimeoutActionNode();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool dispatchEvent(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    bool updateSelf(System*, const NodeState*, const Rect*, float) override;
    static TypeDescriptor* getClassType();
protected:
    float m_elapsed, m_timeout; // retail +10/+14
};
} }
#endif
#endif
