// Path [INFERRED] beside the BFMeme CallFunctionAction family.
#include "CallFunctionVariableAction.h"
#if !DEDICATED
#include "Data.h"
#include "Function.h"
#include "Stream.h"
#include "TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x00834B00
CallFunctionVariableAction::CallFunctionVariableAction() : m_result(nullptr) {}
// BF2.exe 0x00834800
unsigned int CallFunctionVariableAction::getObjectSize() { return sizeof(CallFunctionVariableAction); }
// BF2.exe 0x00834930: the base call is Object's folded BF2.exe 0x004553F0.
bool CallFunctionVariableAction::streamProperties(System* system, Stream* stream)
{
    if (!Object::streamProperties(system, stream)) return false;
    if (!stream->streamFunction(system, m_function, "Function", nullptr)) return false;
    return stream->streamData(system, m_result, "Result data", nullptr) != false;
}
// BF2.exe 0x00834990
bool CallFunctionVariableAction::execute(System* system, const Rect*, const NodeState*, const NodeInputEvent*)
{
    if (m_function)
    {
        const bool result = m_function->call(system);
        if (m_result) m_result->setFloat(system, result ? 1.0f : 0.0f);
    }
    return false;
}
// BF2.exe 0x00834A90
TypeDescriptor* CallFunctionVariableAction::getClassType()
{
    // Descriptor 0x0094D974 uses CallFunctionAction's getter (BF2.exe 0x00834A50).
    // BF2.exe 0x00834B00 create; BF2.exe 0x00834A20 addInstance;
    // BF2.exe 0x00834A30 removeInstance; BF2.exe 0x00834A40 getInstanceCount.
    static ClassTypeDescriptor<CallFunctionVariableAction, CallFunctionAction> type("dice::meme::CallFunctionVariableAction");
    return &type;
}
// BF2.exe 0x00834A90
TypeDescriptor* CallFunctionVariableAction::getType() { return getClassType(); }
namespace {
// BF2.exe 0x00871400
TypeDescriptor* const registeredCallFunctionVariableActionType = CallFunctionVariableAction::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(CallFunctionVariableAction) == 12, "client CallFunctionVariableAction storage");
#endif
} }
#endif
