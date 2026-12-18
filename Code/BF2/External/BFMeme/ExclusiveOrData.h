// Descriptor-attested dice::meme::ExclusiveOrData; source path [INFERRED].
#ifndef BFMEME_EXCLUSIVEORDATA_H
#define BFMEME_EXCLUSIVEORDATA_H
#include "LogicalData.h"
#if !DEDICATED
namespace dice { namespace meme {
// Complete 29-slot primary table 0x0094B680; no new virtual slots.
class ExclusiveOrData : public LogicalData
{
public:
    ExclusiveOrData();
    TypeDescriptor* getType() override;
    float getFloat(System*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
