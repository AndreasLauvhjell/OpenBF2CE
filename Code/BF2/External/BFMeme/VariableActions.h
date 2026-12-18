// Path and field names [INFERRED] beside the descriptor-attested variable-action family.
#ifndef BFMEME_VARIABLEACTIONS_H
#define BFMEME_VARIABLEACTIONS_H
#include "SetVariableAction.h"
#include "SetVariableSineAction.h"
#if !DEDICATED
namespace dice { namespace meme {
class SetStringAction : public Action
{
public:
    SetStringAction();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool execute(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_variable; // retail +04, borrowed
    Data* m_data;     // retail +08, borrowed
};
class ToggleVariableAction : public Action
{
public:
    ToggleVariableAction();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool execute(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_variable; // retail +04, borrowed
};
class ModifyVariableAction : public Action
{
public:
    ModifyVariableAction();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool execute(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_variable; // retail +04, borrowed
    float m_modify, m_limit; // retail +08/+0C
};
class SetVariableArrayAction : public SetVariableAction
{
public:
    SetVariableArrayAction();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool execute(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_index; // retail +0C, borrowed
};
class SetVariableSinusAction : public SetVariableSineAction
{
public:
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool onCreate(System*) override;
    bool visit0x34(System*, Stream*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
