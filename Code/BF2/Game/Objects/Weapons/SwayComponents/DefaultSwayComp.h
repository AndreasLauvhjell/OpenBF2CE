// Path:     [INFERRED] a SwayComponents family beside DeviationComponents.
// Contents: [CHOSEN, not recovered] weapon sway for the local player. Retail Battlefield 2 has none.
// The idea comes from the Battlefield 2142 gun sway (a component that adds to the player's mouse
// look, so the view and the aim drift together); the pattern, the hold-breath meter and every tweak
// line here are this tree's own design.
//
// A weapon sways when its template has `ObjectTemplate.createComponent DefaultSwayComp`. The
// component moves neither the weapon model nor the bullet: it adds to the local player's mouse-look
// input, so a server only sees ordinary mouse movement. Servers still load the same tweak lines and
// therefore need the component class too.

#ifndef GAME_OBJECTS_WEAPONS_SWAYCOMPONENTS_DEFAULTSWAYCOMP_H
#define GAME_OBJECTS_WEAPONS_SWAYCOMPONENTS_DEFAULTSWAYCOMP_H

#include <iosfwd>

#include "../../CompTemplateInterfaces.h"
#include "../../WeaponComp.h"
#include "../../../../IO/Console/IConsoleSaveable.h"

namespace dice {
namespace hfe {

namespace io { class PlayerInput; }

namespace world {

class DefaultSwayCompTemplate;
class IWeaponObject;

// The path the view takes. Vertical and horizontal use one amplitude, figure8 and random both.
enum SwayPattern
{
    SwayPattern_Vertical   = 0,
    SwayPattern_Horizontal = 1,
    SwayPattern_Figure8    = 2,
    SwayPattern_Random     = 3
};

// Console spelling: vertical, horizontal, figure8 (also figureeight), random (also randomcircle).
std::ostream& operator<<(std::ostream& stream, SwayPattern pattern);
std::istream& operator>>(std::istream& stream, SwayPattern& pattern);

// Runtime face of a weapon's sway.
class IWeaponSwayComp : public IBase
{
public:
    // Adds this input tick's sway to the mouse-look axes of `input`. Call once per input tick for
    // the local player's active weapon, before the input is quantised into a PlayerAction.
    virtual void updateSway(io::PlayerInput& input, float dt) = 0;
    virtual bool isHolding() const = 0;
    // The hold-breath meter, 1 full to 0 empty.
    virtual float getHoldMeter() const = 0;
    // The sway strength of the soldier's pose, 1 when standing.
    virtual float getPoseScale() const = 0;
};

// Starts a new input tick for the sway components. A component that was not updated in the
// previous tick was not the active one, and starts again from rest.
void advanceSwayTick();
// Ends the input tick: a hold-breath loop that nobody asked for in this tick is stopped.
void endSwayTick();

class DefaultSwayComp : public WeaponComp, public IWeaponSwayComp
{
public:
    explicit DefaultSwayComp(const DefaultSwayCompTemplate* objectTemplate);
    virtual ~DefaultSwayComp();

    virtual void addRef();
    virtual int getRef();
    virtual int release();
    virtual void* queryInterface(unsigned int iid) const;
    virtual unsigned int getInterfaceID() const;

    virtual void updateSway(io::PlayerInput& input, float dt);
    virtual bool isHolding() const;
    virtual float getHoldMeter() const;
    virtual float getPoseScale() const;

private:
    void goIdle(IWeaponObject& weapon);
    void refillMeter(float dt);
    void updateHold(const io::PlayerInput& input, float dt, IWeaponObject& weapon);
    void startHold(IWeaponObject& weapon);
    void stopHold(IWeaponObject& weapon, bool timedOut);
    void patternUnit(float dt, float& unitX, float& unitY);
    float computePoseScale(IObject* weaponObject) const;
    void deliver(io::PlayerInput& input, int look, float units, float& carry) const;

    const DefaultSwayCompTemplate* m_swayTemplate;
    unsigned int m_lastTick;
    bool m_seen;             // updated at least once
    float m_phase;           // position in the pattern, in cycles
    float m_fade;            // sway built up after zooming in, 0..1
    float m_holdScale;       // sway kept by the hold: 1 normally, holdStrength while holding
    float m_meter;           // hold-breath meter, 1 full
    bool m_holding;
    bool m_keyLatch;         // a hold that ran out needs the key up before the next one
    float m_poseScale;
    float m_offsetX;         // where the sway has moved the view, in degrees
    float m_offsetY;
    float m_carryX;          // part of a hundredth of look input not delivered yet
    float m_carryY;
    float m_randomTarget[2]; // random pattern: the point drifted to, and two smoothing stages
    float m_randomSlow[2];
    float m_randomFast[2];
    float m_randomTimer;
};

class DefaultSwayCompTemplate : public IWeaponCompTemplate, public io::IConsoleSaveable
{
public:
    DefaultSwayCompTemplate();
    virtual ~DefaultSwayCompTemplate();

    virtual void addRef();
    virtual int getRef();
    virtual int release();
    virtual void* queryInterface(unsigned int iid) const;
    virtual unsigned int getClassID() const;
    virtual unsigned int getInterfaceID();
    virtual IObjectComponent* createComponent();
    virtual void objectCreated(IObject* object);
    virtual void objectDestroyed(IObject* object);
    virtual void setTemplate(IObjectTemplate* objectTemplate);
    virtual void* queryImplementation(unsigned int classId);
    virtual bool makeScript(io::IStream* stream);

    // The authored values; the console properties write them directly.
    SwayPattern pattern;            // sway.pattern
    float amplitudeX;               // sway.amplitudeX: sideways size in degrees, standing
    float amplitudeY;               // sway.amplitudeY: up/down size in degrees, standing
    float period;                   // sway.period: seconds for one cycle (figure8: the whole 8)
    bool onlyWhenZoomed;            // sway.onlyWhenZoomed
    float fadeIn;                   // sway.fadeIn: seconds to build up after zooming in
    float holdTime;                 // sway.holdTime: seconds a full meter lasts; 0 = no hold
    float holdCooldown;             // sway.holdCooldown: seconds an empty meter takes to fill
    float holdMinMeter;             // sway.holdMinMeter: meter needed to start a hold, 0..1
    float holdStrength;             // sway.holdStrength: sway kept while holding, 0..1
    float holdFadeTime;             // sway.holdFadeTime: seconds to calm down and to come back
    float holdZoomFactor;           // sway.holdZoomFactor: zoom factor while holding; 0 = none
    float poseScaleCrouchOverwrite; // sway.poseScaleCrouchOverwrite; negative = from devMod
    float poseScaleProneOverwrite;  // sway.poseScaleProneOverwrite; negative = from devMod

private:
    int m_refCount;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_WEAPONS_SWAYCOMPONENTS_DEFAULTSWAYCOMP_H
