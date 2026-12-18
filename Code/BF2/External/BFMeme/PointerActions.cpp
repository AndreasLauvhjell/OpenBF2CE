// Path [INFERRED] beside the descriptor-attested DynamicIndexPointer family.
#include "PointerActions.h"
#if !DEDICATED
#include "DynamicIndexPointer.h"
#include "Stream.h"
#include "System.h"
#include "TypeDescriptor.h"
namespace dice { namespace meme {
// BF2.exe 0x00837CD0, inlined constructor.
LockPointerAction::LockPointerAction() : m_inputIndexData(nullptr) {}
// BF2.exe 0x00837A50, inlined constructor calls Data(0).
PlayerInputIndexData::PlayerInputIndexData() : Data(nullptr) {}
// BF2.exe 0x00834A10
unsigned int LockPointerAction::getObjectSize() { return sizeof(LockPointerAction); }
// BF2.exe 0x008149E0
unsigned int UnlockPointerAction::getObjectSize() { return sizeof(UnlockPointerAction); }
// BF2.exe 0x00834A10
unsigned int PlayerInputIndexData::getObjectSize() { return sizeof(PlayerInputIndexData); }
// BF2.exe 0x00837930
int PlayerInputIndexData::getElementCount(System*) { return 4; }

// BF2.exe 0x00837AC0
TypeDescriptor* LockPointerAction::getClassType()
{
    // Table 0x0094E768: BF2.exe 0x00837CD0 create;
    // BF2.exe 0x008379C0 addInstance; BF2.exe 0x008379D0 removeInstance;
    // BF2.exe 0x008379E0 getInstanceCount.
    static ClassTypeDescriptor<LockPointerAction, Action> type("dice::meme::LockPointerAction");
    return &type;
}
// BF2.exe 0x00837AC0
TypeDescriptor* LockPointerAction::getType() { return getClassType(); }
// BF2.exe 0x00837B00
TypeDescriptor* UnlockPointerAction::getClassType()
{
    // Table 0x0094E788: BF2.exe 0x00837CF0 create;
    // BF2.exe 0x008379F0 addInstance; BF2.exe 0x00837A00 removeInstance;
    // BF2.exe 0x00837A10 getInstanceCount.
    static ClassTypeDescriptor<UnlockPointerAction, Action> type("dice::meme::UnlockPointerAction");
    return &type;
}
// BF2.exe 0x00837B00
TypeDescriptor* UnlockPointerAction::getType() { return getClassType(); }
// BF2.exe 0x00837B40
TypeDescriptor* PlayerInputIndexData::getClassType()
{
    // Table 0x0094E7A8: BF2.exe 0x00837A50 create;
    // BF2.exe 0x00837A20 addInstance; BF2.exe 0x00837A30 removeInstance;
    // BF2.exe 0x00837A40 getInstanceCount.
    static ClassTypeDescriptor<PlayerInputIndexData, Data> type("dice::meme::PlayerInputIndexData");
    return &type;
}
// BF2.exe 0x00837B40
TypeDescriptor* PlayerInputIndexData::getType() { return getClassType(); }
namespace {
// BF2.exe 0x008718A0; BF2.exe 0x008718F0; BF2.exe 0x00871940.
TypeDescriptor* const registeredLockPointerActionType = LockPointerAction::getClassType();
TypeDescriptor* const registeredUnlockPointerActionType = UnlockPointerAction::getClassType();
TypeDescriptor* const registeredPlayerInputIndexDataType = PlayerInputIndexData::getClassType();
}
// BF2.exe 0x008378F0
bool LockPointerAction::streamProperties(System* system, Stream* stream)
{
    if (!Action::streamProperties(system, stream)) return false;
    return stream->streamData(system, m_inputIndexData, "Input index data", nullptr) != false;
}
// BF2.exe 0x00837B80. Callers 0x00837BF0/0x00837C30/0x00837C70 pass
// System's Object* from 0x006F2880; names and pointer spelling are [INFERRED].
DynamicIndexPointer* __fastcall castDynamicIndexPointer(Object* object)
{
    if (!object) return nullptr;
    TypeDescriptor* const requested = DynamicIndexPointer::getClassType();
    for (TypeDescriptor* type = object->getType(); type; type = type->getBaseType())
        if (type == requested) return static_cast<DynamicIndexPointer*>(object);
    return nullptr;
}
// BF2.exe 0x00837BF0
bool LockPointerAction::execute(System* system, const Rect*, const NodeState*, const NodeInputEvent*)
{
    DynamicIndexPointer* pointer = castDynamicIndexPointer(system->getPointerObject());
    if (pointer)
    {
        pointer->m_indexOrder[0] = 100;
        pointer->m_indexOrder[1] = 100;
        pointer->m_indexOrder[2] = 100;
        pointer->m_indexOrder[3] = 100;
        pointer->m_assignedCount = 0;
        pointer->m_locked = true;
    }
    return false;
}
// BF2.exe 0x00837C30
bool UnlockPointerAction::execute(System* system, const Rect*, const NodeState*, const NodeInputEvent*)
{
    DynamicIndexPointer* pointer = castDynamicIndexPointer(system->getPointerObject());
    if (pointer)
    {
        pointer->m_indexOrder[0] = 100;
        pointer->m_indexOrder[1] = 100;
        pointer->m_indexOrder[2] = 100;
        pointer->m_indexOrder[3] = 100;
        pointer->m_assignedCount = 0;
        pointer->m_locked = false;
    }
    return false;
}
// BF2.exe 0x00837C70
float PlayerInputIndexData::getFloatElement(System* system, int index)
{
    if (index < 4)
    {
        DynamicIndexPointer* pointer = castDynamicIndexPointer(system->getPointerObject());
        if (pointer)
        {
            for (int i = 0; i < 4; ++i)
                if (pointer->m_indexOrder[i] == index + 1) return static_cast<float>(i);
            return 0.0f;
        }
    }
    return 0.0f;
}
#if defined(_M_IX86)
static_assert(sizeof(LockPointerAction) == 8, "client LockPointerAction storage");
static_assert(sizeof(UnlockPointerAction) == 4, "client UnlockPointerAction storage");
static_assert(sizeof(PlayerInputIndexData) == 8, "client PlayerInputIndexData storage");
#endif
} }
#endif
