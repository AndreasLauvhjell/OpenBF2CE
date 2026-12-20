// Menu movement effect. [INFERRED] Source placement.

#include "Bf2MoveEffect.h"
#if !DEDICATED
#include "../External/BFMeme/TypeDescriptor.h"
namespace dice { namespace meme {

// BF2.exe 0x007CB6A0
Bf2MoveEffect::Bf2MoveEffect(Data* direction, Data* length)
    : MoveEffect(direction, length) {}
Bf2MoveEffect::~Bf2MoveEffect() {}                           // 835660, nothing owned

// BF2.exe 0x007CB620
TypeDescriptor* Bf2MoveEffect::getClassType()
{
    // Complete eight-slot metadata937A04; independent counter A22B10.
    // BF2.exe 0x007CB5B0 addInstance.
    // BF2.exe 0x007CB5C0 removeInstance.
    // BF2.exe 0x007CB5D0 getInstanceCount.
    static ClassTypeDescriptor<Bf2MoveEffect, MoveEffect> type("dice::meme::Bf2MoveEffect");
    return &type;
}
TypeDescriptor* Bf2MoveEffect::getType() { return getClassType(); }
namespace {
TypeDescriptor* const registeredBf2MoveEffectType = Bf2MoveEffect::getClassType();
}

// 7CDFC0 is the image's folded one-store setter, shared with
// Bf2PictureNode's texture slot and Bf2ObjectMarkerNode's object count.
// BF2.exe 0x007CDFC0
bool Bf2MoveEffect::setDirection(Data* direction)
{ m_direction = direction; return true; }
// BF2.exe 0x007CFFA0
bool Bf2MoveEffect::setLength(Data* length)
{ m_length = length; return true; }

#if defined(_M_IX86)
static_assert(sizeof(Bf2MoveEffect) == 12, "native Bf2MoveEffect storage");
static_assert(sizeof(ClassTypeDescriptor<Bf2MoveEffect, MoveEffect>) == 16,
    "Bf2MoveEffect metadata");
#endif
} }
#endif
