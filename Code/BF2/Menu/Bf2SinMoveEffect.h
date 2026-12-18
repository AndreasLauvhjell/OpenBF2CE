// Descriptor-attested sinusoidal movement effect; source placement [INFERRED].
#ifndef MENU_BF2SINMOVEEFFECT_H
#define MENU_BF2SINMOVEEFFECT_H
#include "../External/BFMeme/SinMoveEffect.h"
#if !DEDICATED
namespace dice { namespace meme {
class Bf2SinMoveEffect : public SinMoveEffect
{
public:
    Bf2SinMoveEffect();
    TypeDescriptor* getType() override;
    static TypeDescriptor* getClassType();
};
} }
#endif
#endif
