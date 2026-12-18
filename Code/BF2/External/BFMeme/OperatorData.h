// Descriptor-attested arithmetic Data family; source placement [INFERRED].
#ifndef BFMEME_OPERATORDATA_H
#define BFMEME_OPERATORDATA_H
#include "Data.h"
#if !DEDICATED
namespace dice { namespace meme {
// Primary table 0x0094D428 has the same 28 slots as Data.
class OperatorData : public Data
{
public:
    explicit OperatorData(const char* name = nullptr);
    ~OperatorData() override;
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    int getCharacter(System*, int character) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_first;   // +08, borrowed; names follow the property labels.
    Data* m_second;  // +0C, borrowed
private:
    float m_cachedValue; // +10
    char* m_text;         // +14, owned scalar allocation
};
// Tables 0x0094D538/0x0094D5A8/0x0094D618/0x0094D688 add no slots.
class AddData : public OperatorData
{
public:
    TypeDescriptor* getType() override;
    float getFloat(System*) override;
    static TypeDescriptor* getClassType();
};
class SubData : public OperatorData
{
public:
    TypeDescriptor* getType() override;
    float getFloat(System*) override;
    static TypeDescriptor* getClassType();
};
class MulData : public OperatorData
{
public:
    TypeDescriptor* getType() override;
    float getFloat(System*) override;
    static TypeDescriptor* getClassType();
};
class DivData : public OperatorData
{
public:
    TypeDescriptor* getType() override;
    float getFloat(System*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
