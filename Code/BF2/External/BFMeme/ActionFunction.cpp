// Path [INFERRED] beside the BFMeme Function/Action family.
#include "ActionFunction.h"
#if !DEDICATED
#include "Action.h"
#include "Node.h"
#include "Stream.h"
#include "System.h"
#include "TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x0082F590
ActionFunction::ActionFunction() : Function(nullptr), m_action(nullptr) {}
unsigned int ActionFunction::getObjectSize() { return sizeof(ActionFunction); } // 834800
// BF2.exe 0x0082F620
TypeDescriptor* ActionFunction::getClassType()
{
    // Table 0x0094B974: BF2.exe 0x0082F580 getBaseType; BF2.exe 0x0082F590 create;
    // BF2.exe 0x0082F5C0 addInstance; BF2.exe 0x0082F5D0 removeInstance;
    // BF2.exe 0x0082F5E0 getInstanceCount.
    static ClassTypeDescriptor<ActionFunction, Function> type("dice::meme::ActionFunction");
    return &type;
}
// BF2.exe 0x0082F620
TypeDescriptor* ActionFunction::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008707F0
TypeDescriptor* const registeredActionFunctionType = ActionFunction::getClassType();
}
// BF2.exe 0x0082F540
bool ActionFunction::streamProperties(System* system, Stream* stream)
{
    if (!Function::streamProperties(system, stream)) return false;
    return stream->streamAction(system, m_action, "Action", nullptr) != false;
}
// BF2.exe 0x0082F4D0
bool ActionFunction::call(System* system)
{
    if (m_action)
    {
        const NodeInputEvent event{1, 0, 1.0f, 1.0f, 0};
        // 6D8760/6B5900 are nonvirtual LEAs of System+28/+04; neither calls out.
        m_action->execute(system, system->getBounds(), system->getNodeState(), &event);
    }
    return true; // the shipped function discards the action's result
}
#if defined(_M_IX86)
static_assert(sizeof(ActionFunction) == 12, "client ActionFunction storage");
#endif
} }
#endif
