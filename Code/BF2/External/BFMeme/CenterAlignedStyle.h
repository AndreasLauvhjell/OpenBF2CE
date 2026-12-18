// Descriptor-attested class; source path [INFERRED] beside Style.cpp.
#ifndef BFMEME_CENTERALIGNEDSTYLE_H
#define BFMEME_CENTERALIGNEDSTYLE_H
#include "Style.h"
#if !DEDICATED
namespace dice { namespace meme {
// Primary table 0x0094B890 retains the complete Style virtual order.
class CenterAlignedStyle : public Style
{
public:
    CenterAlignedStyle();
    TypeDescriptor* getType() override;
    void drawText(System*, Data*, int, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
