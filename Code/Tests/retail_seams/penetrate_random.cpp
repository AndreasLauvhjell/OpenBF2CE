// [TEMP] [CHOSEN, not recovered] Preserve the file-local production symbols.
#include "../../BF2/Game/Objects/Projectiles/PenetrateComponents/DefaultPenetrateComp.cpp"
#include "penetrate_random.h"
namespace retail_seam {
dice::hfe::world::DefaultPenetrateComp* makePenetrate(
    dice::hfe::world::DefaultPenetrateCompTemplate* objectTemplate, dice::hfe::world::IObject* owner)
{
    auto* object = new dice::hfe::world::DefaultPenetrateComp(objectTemplate);
    object->setObject(owner);
    object->init(owner); // ELF component +0x08 and +0x0C.
    return object;
}
void destroyPenetrate(dice::hfe::world::DefaultPenetrateComp* object) { delete object; }
int penetrateRandomStep(int seed) { return dice::hfe::world::penetrateRandomStep(seed); }
float penetrateRandomDeviation(int state, float scale) { return static_cast<float>(dice::hfe::world::penetrateRandomDeviation(state, scale)); }
bf2x87::Real penetrateRandomDeviationExtended(int state, float scale) { return dice::hfe::world::penetrateRandomDeviation(state, scale); }
void penetrateRandomDraws(int seed, unsigned int (&steps)[4], float (&raw)[2])
{
    using namespace dice::hfe::world;
    steps[0] = penetrateRandomHalfStep(static_cast<unsigned int>(seed), 24112, true);
    steps[1] = penetrateRandomHalfStep(steps[0], 26143, false);
    steps[2] = penetrateRandomHalfStep(steps[1], 24112, true);
    steps[3] = penetrateRandomHalfStep(steps[2], 26143, false);
    for (int i = 0; i != 2; ++i)
        raw[i] = static_cast<float>(((static_cast<int>(steps[i * 2 + 1]) >> 7) | 1) + 1);
}
int penetrateRandomState() { return dice::hfe::world::g_penetrateRandomState; }
void setPenetrateRandomState(int state) { dice::hfe::world::g_penetrateRandomState = state; }
}
