// Path and field names [INFERRED]; identities are descriptor-attested in BF2.exe.
#ifndef BFMEME_POINTERACTIONS_H
#define BFMEME_POINTERACTIONS_H
#include "Action.h"
#include "Data.h"
#if !DEDICATED
namespace dice { namespace meme {
class DynamicIndexPointer;
// [INFERRED] helper spelling; BF2.exe 0x00837B80 preserves the object pointer.
DynamicIndexPointer* __fastcall castDynamicIndexPointer(Object*);

// Complete inherited 17-slot tables 0x0094E8C0 and 0x0094E908.
class LockPointerAction : public Action
{
public:
    LockPointerAction();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool execute(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_inputIndexData; // +04; streamed but not read by execute
};
class UnlockPointerAction : public Action
{
public:
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool execute(System*, const Rect*, const NodeState*, const NodeInputEvent*) override;
    static TypeDescriptor* getClassType();
};
// Complete inherited 28-slot table 0x0094E7C8.
class PlayerInputIndexData : public Data
{
public:
    PlayerInputIndexData();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    float getFloatElement(System*, int index) override;
    int getElementCount(System*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
