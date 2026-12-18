// Path [INFERRED] beside the descriptor-attested MoveEffect family.
#ifndef BFMEME_SINMOVEEFFECT_H
#define BFMEME_SINMOVEEFFECT_H
#include "MoveEffect.h"
#if !DEDICATED
namespace dice { namespace meme {
class SinMoveEffect : public MoveEffect
{
public:
    SinMoveEffect();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool drawCharacter(System*, int, FontHandle, int, Quad*, RenderContext*) override;
    bool drawTexture(System*, TextureHandle, Quad*, RenderContext*) override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
