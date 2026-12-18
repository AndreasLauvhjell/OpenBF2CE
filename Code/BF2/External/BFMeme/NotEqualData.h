// Descriptor-attested dice::meme::NotEqualData; source path [INFERRED].
#ifndef BFMEME_NOTEQUALDATA_H
#define BFMEME_NOTEQUALDATA_H
#include "LogicalData.h"
#if !DEDICATED
namespace dice { namespace meme {
// Complete 29-slot primary table 0x0094B478; no new virtual slots.
class NotEqualData : public LogicalData
{
public:
    NotEqualData();
    TypeDescriptor* getType() override;
    float getFloat(System*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
