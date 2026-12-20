// [TEMP] [CHOSEN, not recovered] Preserve the file-local production symbols.
#include "../../BF2/Game/Objects/Projectiles/RicochetComponents/DefaultRicochetComp.cpp"
#include "ricochet_random.h"
namespace retail_seam {
dice::hfe::world::DefaultRicochetComp* makeRicochet(
    dice::hfe::world::DefaultRicochetCompTemplate* objectTemplate, dice::hfe::world::IObject* owner)
{
    auto* object = new dice::hfe::world::DefaultRicochetComp(objectTemplate);
    object->setObject(owner);
    object->init(owner); // ELF component +0x08 and +0x0C are distinct owner fields.
    return object;
}
void destroyRicochet(dice::hfe::world::DefaultRicochetComp* object) { delete object; }
int ricochetRandomStep(int seed) { return dice::hfe::world::ricochetRandomStep(seed); }
float ricochetRandomDeviation(int state) { return static_cast<float>(dice::hfe::world::ricochetRandomDeviation(state)); }
bf2x87::Real ricochetRandomDeviationExtended(int state) { return dice::hfe::world::ricochetRandomDeviation(state); }
void ricochetRandomDraws(int seed, unsigned int (&steps)[4], float (&raw)[2])
{
    using namespace dice::hfe::world;
    steps[0] = ricochetRandomHalfStep(static_cast<unsigned int>(seed), 24112, true);
    steps[1] = ricochetRandomHalfStep(steps[0], 26143, false);
    steps[2] = ricochetRandomHalfStep(steps[1], 24112, true);
    steps[3] = ricochetRandomHalfStep(steps[2], 26143, false);
    for (int i = 0; i != 2; ++i)
        raw[i] = static_cast<float>(((static_cast<int>(steps[i * 2 + 1]) >> 7) | 1) + 1);
}
int ricochetRandomState() { return dice::hfe::world::g_ricochetRandomState; }
void setRicochetRandomState(int state) { dice::hfe::world::g_ricochetRandomState = state; }
}
