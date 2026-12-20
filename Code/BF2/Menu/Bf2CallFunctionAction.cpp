// HUD function action borrowing its Function; destruction does not delete the target.
#include "Bf2CallFunctionAction.h"
#if !DEDICATED
#include "../External/BFMeme/TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x007CFF80
Bf2CallFunctionAction::Bf2CallFunctionAction() {}         // 7CFF80, base then vptr only
// BF2.exe 0x007CFF40
TypeDescriptor* Bf2CallFunctionAction::getClassType()
{
    // BF2.exe 0x007CFF10 addInstance.
    // BF2.exe 0x007CFF20 removeInstance.
    // BF2.exe 0x007CFF30 getInstanceCount.
    static ClassTypeDescriptor<Bf2CallFunctionAction, CallFunctionAction>
        type("dice::meme::Bf2CallFunctionAction");
    return &type;
}
TypeDescriptor* Bf2CallFunctionAction::getType() { return getClassType(); }
// BF2.exe 0x007CFFA0
bool Bf2CallFunctionAction::setFunction(Function* function)
{
    m_function = function;
    return true;
}
#if defined(_M_IX86)
static_assert(sizeof(Bf2CallFunctionAction) == 8, "client Bf2CallFunctionAction");
#endif
} }
#endif
