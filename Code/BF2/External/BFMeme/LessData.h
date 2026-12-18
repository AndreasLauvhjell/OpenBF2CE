// Descriptor-attested dice::meme::LessData; source path [INFERRED].
#ifndef BFMEME_LESSDATA_H
#define BFMEME_LESSDATA_H
#include "LogicalData.h"
#if !DEDICATED
namespace dice { namespace meme {
// Complete 29-slot primary table 0x0094B5A8; no new virtual slots.
class LessData : public LogicalData
{
public:
    LessData();
    TypeDescriptor* getType() override;
    float getFloat(System*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
