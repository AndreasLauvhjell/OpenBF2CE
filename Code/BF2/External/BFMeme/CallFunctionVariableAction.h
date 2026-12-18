// Descriptor-attested action; source placement and field name [INFERRED].
#ifndef BFMEME_CALLFUNCTIONVARIABLEACTION_H
#define BFMEME_CALLFUNCTIONVARIABLEACTION_H
#include "CallFunctionAction.h"
#if !DEDICATED
namespace dice { namespace meme {
class Data;
// Primary table 0x0094DA28 adds no slots to CallFunctionAction.
class CallFunctionVariableAction : public CallFunctionAction
{
public:
    CallFunctionVariableAction();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool execute(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_result; // +08, borrowed
};
} }
#endif
#endif
