// Descriptor-attested effect; source placement [INFERRED].
#ifndef BFMEME_MULTIPLYCOLOREFFECT_H
#define BFMEME_MULTIPLYCOLOREFFECT_H
#include "ColorEffect.h"
#if !DEDICATED
namespace dice { namespace meme {
// Complete inherited 21-slot table 0x0094DDC8.
class MultiplyColorEffect : public ColorEffect
{
public:
    TypeDescriptor* getType() override;
    bool drawCharacter(System*, int, FontHandle, int, Quad*, RenderContext*) override;
    bool drawTexture(System*, TextureHandle, Quad*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
