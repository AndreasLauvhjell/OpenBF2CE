// [TEMP] [CHOSEN, not recovered] Compile the production TU with its own flags.
#include "../../BF2/Game/Objects/Weapons/DeviationComponents/DeviationComp.cpp"
#include "deviation_table.h"
#include <cstdlib>
namespace retail_seam {
using namespace dice::hfe::world;
namespace {
struct ConstructorOnlyDeviation : DeviationComp
{
    explicit ConstructorOnlyDeviation(DeviationCompTemplate* value) : DeviationComp(value) {}
    void addRef() override { WeaponComp::addRef(); }
    int getRef() override { return WeaponComp::getRef(); }
    int release() override { return WeaponComp::release(); }
    void* queryInterface(unsigned int iid) const override { return WeaponComp::queryInterface(iid); }
    void setAIDeviation(float) override { std::abort(); } // Not modeled by this constructor fixture.
    static unsigned int seed(const DeviationComp* value)
    {
        const auto field = &ConstructorOnlyDeviation::m_random;
        return (value->*field).m_seed;
    }
    static void fields(const DeviationComp* value, float (&values)[4], DeviationCompTemplate*& objectTemplate)
    {
        values[0] = value->*&ConstructorOnlyDeviation::m_deviation;
        values[1] = value->*&ConstructorOnlyDeviation::m_fireDeviation;
        values[2] = value->*&ConstructorOnlyDeviation::m_cachedDeviationX;
        values[3] = value->*&ConstructorOnlyDeviation::m_cachedDeviationY;
        objectTemplate = value->*&ConstructorOnlyDeviation::m_template;
    }
    static void setFields(DeviationComp* value, const float (&values)[4])
    {
        value->*&ConstructorOnlyDeviation::m_deviation = values[0];
        value->*&ConstructorOnlyDeviation::m_fireDeviation = values[1];
        value->*&ConstructorOnlyDeviation::m_cachedDeviationX = values[2];
        value->*&ConstructorOnlyDeviation::m_cachedDeviationY = values[3];
    }
};
}
void setDeviationTableInitialized(bool value) { dice::hfe::world::g_normalTableInitialized = value; }
const float* deviationNormalTable() { return dice::hfe::world::g_normalTable; }
void setDeviationSample(unsigned int index, float value)
{
    if (index >= 1024) std::abort();
    dice::hfe::world::g_normalTable[index] = value;
}
void setDeviationFields(DeviationComp* value, const float (&values)[4])
{ ConstructorOnlyDeviation::setFields(value,values); }
DeviationComp* makeDeviation(DeviationCompTemplate* value) { return new ConstructorOnlyDeviation(value); }
void destroyDeviation(DeviationComp* value) { delete value; }
unsigned int deviationRandomState(const DeviationComp* value)
{ return ConstructorOnlyDeviation::seed(value); }
void deviationFields(const DeviationComp* value, float (&values)[4], DeviationCompTemplate*& objectTemplate)
{ ConstructorOnlyDeviation::fields(value, values, objectTemplate); }
}
