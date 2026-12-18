// Descriptor-attested dice::meme::LessEqualData; source path [INFERRED].
#ifndef BFMEME_LESSEQUALDATA_H
#define BFMEME_LESSEQUALDATA_H
#include "LogicalData.h"
#if !DEDICATED
namespace dice { namespace meme {
// Complete 29-slot primary table 0x0094B510; no new virtual slots.
class LessEqualData : public LogicalData
{
public:
    LessEqualData();
    TypeDescriptor* getType() override;
    float getFloat(System*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
