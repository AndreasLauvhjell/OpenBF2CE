// Source placement [INFERRED] beside the menu movement-effect family.
#include "Bf2SinMoveEffect.h"
#if !DEDICATED
#include "../External/BFMeme/TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x007CB6E0: factory initializes both borrowed expressions to null.
Bf2SinMoveEffect::Bf2SinMoveEffect() : SinMoveEffect() {}
// BF2.exe 0x007CB660
TypeDescriptor* Bf2SinMoveEffect::getClassType()
{
    // Descriptor 0x00937A24: BF2.exe 0x007CB5E0 getBaseType;
    // BF2.exe 0x007CB6E0 create; BF2.exe 0x007CB5F0 addInstance;
    // BF2.exe 0x007CB600 removeInstance; BF2.exe 0x007CB610 getInstanceCount.
    static ClassTypeDescriptor<Bf2SinMoveEffect, SinMoveEffect> type("dice::meme::Bf2SinMoveEffect");
    return &type;
}
// BF2.exe 0x007CB660
TypeDescriptor* Bf2SinMoveEffect::getType() { return getClassType(); }
namespace {
// BF2.exe 0x0086BB30
TypeDescriptor* const registeredBf2SinMoveEffectType = Bf2SinMoveEffect::getClassType();
}
#if defined(_M_IX86)
static_assert(sizeof(Bf2SinMoveEffect) == 12, "client Bf2SinMoveEffect storage");
#endif
} }
#endif
