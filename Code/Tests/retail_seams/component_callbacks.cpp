// [TEMP] [CHOSEN, not recovered] Only callbacks are fixtures; component bodies stay real.
#include "component_callbacks.h"
#include "callback_boundaries.h"
#include "refill_player_boundary.h"
namespace retail_seam {
using namespace dice::hfe;
using namespace dice::hfe::world;
struct CoolingFixture::State : CoolingLogicBoundary {
    IGameLogic* previous;
    bool (*answer)(void*);
    void* context;
    mutable unsigned int count=0;
    State(bool (*a)(void*),void* c) : previous(gameLogic),answer(a),context(c) { gameLogic=this; }
    ~State() { gameLogic=previous; }
    bool isServer() const override {
        // ELF coolWeapon 0x0825483B: +0x13C, receiver only.
        if (!answer) unexpectedCallback("CoolingFixture::isServer without answer");
        ++count; return answer(context);
    }
};
CoolingFixture::CoolingFixture(bool (*a)(void*),void* c) : m_state(new State(a,c)) {}
CoolingFixture::~CoolingFixture() { delete m_state; }
unsigned int CoolingFixture::calls() const { return m_state->count; }
struct AmmoLinkFixture::State : AmmoLinkBoundary {
    void (*ammo)(void*,unsigned int,int);
    void (*magazines)(void*,int);
    void* context;
    State(void (*a)(void*,unsigned int,int),void (*m)(void*,int),void* c) : ammo(a),magazines(m),context(c) {}
    void setAmmoInMag(unsigned int index,int rounds) override {
        // ELF postFire 0x08257904: +0x50, receiver, zero, magazine[0].
        if (!ammo) unexpectedCallback("AmmoLinkFixture::setAmmoInMag without observer");
        ammo(context,index,rounds);
    }
    void setCurrentNrOfMags(int count) override {
        // ELF refillInternal/reloadMag: +0x9C, receiver and vector size.
        if (!magazines) unexpectedCallback("AmmoLinkFixture::setCurrentNrOfMags without observer");
        magazines(context,count);
    }
};
AmmoLinkFixture::AmmoLinkFixture(void (*a)(void*,unsigned int,int),void (*m)(void*,int),void* c)
    : m_state(new State(a,m,c)) {}
AmmoLinkFixture::~AmmoLinkFixture() { delete m_state; }
IWeaponObject* AmmoLinkFixture::get() const { return m_state; }
struct ReplenishingFixture::State {
    struct Object : ReplenishingAmmoComp {
        float (*answer)(void*);
        void* context;
        mutable unsigned int count=0;
        Object(ReplenishingAmmoCompTemplate* t,float (*a)(void*),void* c)
            : ReplenishingAmmoComp(t),answer(a),context(c) { setObject(nullptr); WeaponComp::init(nullptr); }
        float getAbility() const override {
            // ELF getMagVectorSize 0x0825B2ED: self +0xF4, receiver only.
            if (!answer) unexpectedCallback("ReplenishingFixture::getAbility without answer");
            ++count; return answer(context);
        }
    };
    ReplenishingAmmoCompTemplate objectTemplate;
    Object object;
    State(float (*a)(void*),void* c) : object(&objectTemplate,a,c) {}
};
ReplenishingFixture::ReplenishingFixture(float (*a)(void*),void* c) : m_state(new State(a,c)) {}
ReplenishingFixture::~ReplenishingFixture() { delete m_state; }
ReplenishingAmmoComp* ReplenishingFixture::get() const { return &m_state->object; }
ReplenishingAmmoCompTemplate* ReplenishingFixture::objectTemplate() const { return &m_state->objectTemplate; }
unsigned int ReplenishingFixture::abilityCalls() const { return m_state->object.count; }
struct RefillPlayerFixture::State : RefillPlayerBoundary {
    IObject* (*vehicle)(void*)=nullptr;
    void* vehicleContext=nullptr;
    void (*stamp)(void*,unsigned int,bool);
    void* context;
    unsigned int count=0;
    State(void (*s)(void*,unsigned int,bool),void* c) : stamp(s),context(c) {}
    IObject* getDefaultVehicle() override {
        if (!vehicle) unexpectedCallback("RefillPlayerFixture::getDefaultVehicle without answer");
        return vehicle(vehicleContext);
    }
    void setGaveAmmoAtTick(unsigned int tick,bool giving) override {
        // ELF refillPercent 0x08257501..0x08257515: player +0x230(tick, false).
        if (!stamp) unexpectedCallback("RefillPlayerFixture::setGaveAmmoAtTick without observer");
        ++count; stamp(context,tick,giving);
    }
};
RefillPlayerFixture::RefillPlayerFixture(void (*s)(void*,unsigned int,bool),void* c)
    : m_state(new State(s,c)) {}
RefillPlayerFixture::~RefillPlayerFixture() { delete m_state; }
IPlayer* RefillPlayerFixture::get() const { return m_state; }
unsigned int RefillPlayerFixture::calls() const { return m_state->count; }
void RefillPlayerFixture::defaultVehicleAnswer(IObject* (*answer)(void*),void* context)
{ m_state->vehicle=answer; m_state->vehicleContext=context; }
}
