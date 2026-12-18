// Descriptor-attested class; source path [INFERRED] beside Style.cpp.
#ifndef BFMEME_RIGHTALIGNEDSTYLE_H
#define BFMEME_RIGHTALIGNEDSTYLE_H
#include "Style.h"
#if !DEDICATED
namespace dice { namespace meme {
// Primary table 0x0094B7F0 inherits all 23 Style slots except type and drawing.
class RightAlignedStyle : public Style
{
public:
    RightAlignedStyle();
    TypeDescriptor* getType() override;
    void drawText(System*, Data*, int, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
