// Descriptor-attested class; source path [INFERRED].
#ifndef BFMEME_ROTATEAROUNDCOORDINATEEFFECT_H
#define BFMEME_ROTATEAROUNDCOORDINATEEFFECT_H
#include "RotateEffect.h"
#if !DEDICATED
namespace dice { namespace meme {
// Complete 21-slot primary table 0x0094BCC8; no added virtuals.
class RotateAroundCoordinateEffect : public RotateEffect
{
public:
    RotateAroundCoordinateEffect();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool drawCharacter(System*, int, FontHandle, int, Quad*, RenderContext*) override;
    bool drawTexture(System*, TextureHandle, Quad*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_x; // +0C, borrowed
    Data* m_y; // +10, borrowed
};
} }
#endif
#endif
