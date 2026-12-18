// Path [INFERRED] beside the attested BFMeme Style.cpp.
#ifndef BFMEME_SINGLELINESTYLE_H
#define BFMEME_SINGLELINESTYLE_H
#include "Style.h"
#if !DEDICATED
namespace dice { namespace meme {
// Complete inherited 23-slot table 0x0094EAD0.
class SingleLineStyle : public Style
{
public:
    SingleLineStyle();
    TypeDescriptor* getType() override;
    void drawText(System*, Data*, int, const Rect*, const Rect*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
