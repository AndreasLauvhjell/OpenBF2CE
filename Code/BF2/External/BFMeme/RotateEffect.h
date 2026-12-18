// Descriptor-attested class; source path [INFERRED].
#ifndef BFMEME_ROTATEEFFECT_H
#define BFMEME_ROTATEEFFECT_H
#include "Effect.h"
#if !DEDICATED
namespace dice { namespace meme {
class Data;
// Complete 21-slot primary table 0x0094BC70; data links are borrowed.
class RotateEffect : public Effect
{
public:
    RotateEffect();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool drawCharacter(System*, int, FontHandle, int, Quad*, RenderContext*) override;
    bool drawTexture(System*, TextureHandle, Quad*, RenderContext*) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_startAngle;       // +04, "Start angle"
    Data* m_angleMultiplier;  // +08, "Angle multiplyer"
};
} }
#endif
#endif
