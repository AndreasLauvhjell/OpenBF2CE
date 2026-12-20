// [TEMP] [CHOSEN, not recovered] Caller-supplied answers to inspected callbacks.
#pragma once
#include "component_state.h"
namespace retail_seam {
class CoolingFixture {
public:
    // Publishes an IGameLogic whose only callable slot is isServer. Restores the previous global.
    CoolingFixture(bool (*answer)(void*), void* context);
    ~CoolingFixture();
    unsigned int calls() const;
private:
    struct State; State* m_state;
    CoolingFixture(const CoolingFixture&)=delete;
    CoolingFixture& operator=(const CoolingFixture&)=delete;
};
class AmmoLinkFixture {
public:
    // setAmmoInMag passes (magazine index, rounds); setCurrentNrOfMags passes a count.
    AmmoLinkFixture(void (*ammo)(void*,unsigned int,int), void (*magazines)(void*,int), void* context);
    ~AmmoLinkFixture();
    dice::hfe::world::IWeaponObject* get() const;
private:
    struct State; State* m_state;
    AmmoLinkFixture(const AmmoLinkFixture&)=delete;
    AmmoLinkFixture& operator=(const AmmoLinkFixture&)=delete;
};
class ReplenishingFixture {
public:
    ReplenishingFixture(float (*ability)(void*), void* context);
    ~ReplenishingFixture();
    dice::hfe::world::ReplenishingAmmoComp* get() const;
    dice::hfe::world::ReplenishingAmmoCompTemplate* objectTemplate() const;
    unsigned int abilityCalls() const;
private:
    struct State; State* m_state;
    ReplenishingFixture(const ReplenishingFixture&)=delete;
    ReplenishingFixture& operator=(const ReplenishingFixture&)=delete;
};
class RefillPlayerFixture {
public:
    RefillPlayerFixture(void (*stamp)(void*,unsigned int,bool), void* context);
    ~RefillPlayerFixture();
    dice::hfe::world::IPlayer* get() const;
    unsigned int calls() const;
    void defaultVehicleAnswer(dice::hfe::world::IObject* (*)(void*), void* context);
private:
    struct State; State* m_state;
    RefillPlayerFixture(const RefillPlayerFixture&)=delete;
    RefillPlayerFixture& operator=(const RefillPlayerFixture&)=delete;
};
}
