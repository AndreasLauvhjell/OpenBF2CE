// [TEMP] [CHOSEN, not recovered] Keep production symbols file-local.
#include "../../BF2/Game/Objects/Fx/ParticleTemplate.cpp"
#include "normal_random.h"
namespace retail_seam {
void setNormalRandomCache(bool valid, float value)
{
    dice::hfe::normalSecondIsValid = valid;
    dice::hfe::normalSecond = value;
}
void normalRandomCache(bool& valid, float& value)
{
    valid = dice::hfe::normalSecondIsValid;
    value = dice::hfe::normalSecond;
}
}
