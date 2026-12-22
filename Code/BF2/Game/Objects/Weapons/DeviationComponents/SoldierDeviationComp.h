// Path:     attested by the retail Debug diagnostic in SoldierDeviationComp.cpp.
// Contents: complete soldier movement/pose deviation runtime recovered from BF2 1.50.

#ifndef GAME_OBJECTS_WEAPONS_DEVIATIONCOMPONENTS_SOLDIERDEVIATIONCOMP_H
#define GAME_OBJECTS_WEAPONS_DEVIATIONCOMPONENTS_SOLDIERDEVIATIONCOMP_H

#include "DeviationComp.h"
#include "../../../../Platform/X87Compat.h"

namespace dice {
namespace hfe {
namespace world {

class SoldierDeviationComp : public DeviationComp
{
public:
    explicit SoldierDeviationComp(SoldierDeviationCompTemplate* objectTemplate);
    virtual ~SoldierDeviationComp();

    virtual void addRef();
    virtual int getRef();
    virtual int release();
    virtual void* queryInterface(unsigned int iid) const;
    virtual unsigned int getInterfaceID() const;

    virtual void updateComponent(float seconds, unsigned int flags);
    virtual void updateDeviation(io::PlayerInput input, bool movementState, bool firing);
    virtual void setZoom(int zoom);
    virtual void disable();
    virtual void reset();
    virtual float getMinDeviation() const;
    virtual float getMaxDeviation() const;
#if DEDICATED && !defined(_MSC_VER)
    // [CHOSEN, not recovered] Native carrier for unspilled ST(0), without a virtual-slot change.
    bf2x87::Real getMaxDeviationExtended() const;
#endif
    virtual void setAIDeviation(float deviation);

    // [CHOSEN, not recovered] Visible deviation: the parts of the last updateDeviation, all with the
    // pose and zoom factors. Not virtual, so the retail layout stays.
    float getSteadyDeviation() const;   // everything but the fire term
    float getBaseDeviation() const;     // the weapon's minDev alone
    float getFirePartDeviation() const; // the fire term alone, as it is now

private:
    /* +0x2C */ int m_soldierRefCount;
    /* +0x30 */ float m_turnDeviation;
    /* +0x34 */ float m_speedDeviation;
    /* +0x38 */ float m_miscDeviation;
    /* +0x3C */ float m_poseModifier;
    /* +0x40 */ float m_zoomModifier;
    /* +0x44 */ bool m_zoomed;
    /* +0x45 */ unsigned char m_padding45[3];
    /* +0x48 */ Random m_soldierRandom; // Retail constructs it; no recovered body samples it.
    /* +0x4C */ float m_aiDeviation;
    /* +0x50 */ SoldierDeviationCompTemplate* m_soldierTemplate;
};

#if defined(_M_IX86) || defined(__i386__)
static_assert(sizeof(SoldierDeviationComp) == 0x54,
              "SoldierDeviationComp must match the shipped x86 layout");
#endif

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_WEAPONS_DEVIATIONCOMPONENTS_SOLDIERDEVIATIONCOMP_H
