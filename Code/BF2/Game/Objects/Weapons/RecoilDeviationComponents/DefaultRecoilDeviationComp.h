// Path:     [INFERRED] a RecoilDeviationComponents family beside DeviationComponents.
// Contents: [CHOSEN, not recovered] visible deviation of one weapon. Retail Battlefield 2 has none.
//
// A weapon takes part when its template has `ObjectTemplate.createComponent DefaultRecoilDeviationComp`.
// The component turns the weapon's own deviation values into a sway size and a sideways kick. It works
// only together with the other components of the weapon:
//
//   SoldierDeviationComp    gives the deviation; applies no spread while this comp is active
//   SoldierBasedRecoilComp  adds the kick and the spray pattern to the sideways recoil
//
// Optional neighbours (other features; this file does not include them and works without them):
//   a sway component        may ask getSwayAmplitude / getHoldFloor / getSwayRampTime / getHoldRemovesAll
//                           and move the aim with the amplitude. Without one there is no visible sway.
//   bipod, free aim         nothing to do here: the bipod modifier is already part of the deviation,
//                           and free aim only changes where the client shows the aim.
//
// The global switches are openbf2(.sv).deviation.* (Core/DeviationVisibleSettings.h). Other code asks
// only findVisibleDeviationComp, which returns null when the weapon behaves as in retail.

#ifndef GAME_OBJECTS_WEAPONS_RECOILDEVIATIONCOMPONENTS_DEFAULTRECOILDEVIATIONCOMP_H
#define GAME_OBJECTS_WEAPONS_RECOILDEVIATIONCOMPONENTS_DEFAULTRECOILDEVIATIONCOMP_H

#include "../../CompTemplateInterfaces.h"
#include "../../WeaponComp.h"
#include "../../../../IO/Console/IConsoleSaveable.h"
#include "../../../../Core/DeviationVisibleSettings.h"

namespace dice {
namespace hfe {
namespace world {

class DefaultRecoilDeviationCompTemplate;
class IObject;

// Runtime face of a weapon's visible deviation. Valid to call only on the comp that
// findVisibleDeviationComp returned in the same tick.
class IWeaponRecoilDeviationComp : public IBase
{
public:
    // Sway amplitude in degrees on the larger axis, from the deviation without the fire part.
    virtual float getSwayAmplitude() const = 0;
    // The smallest amplitude a hold may reach, degrees; 0 with holdRemovesAll.
    virtual float getHoldFloor() const = 0;
    // Seconds the amplitude takes to follow a jump in the deviation.
    virtual float getSwayRampTime() const = 0;
    // holdRemovesAll: a hold stops the sway whatever the weapon's sway.holdStrength says.
    virtual bool getHoldRemovesAll() const = 0;
    // The part of the retail random spread that stays, 0..1 (0 when the whole spread became sway and kick).
    virtual float getSpreadShare() const = 0;

    // A shot is being fired: keeps the largest kick of this shot, from the fire part of the deviation
    // the retail spread would have used.
    virtual void noteShot() = 0;
    // Draws the noted shot's kick from `unit` (0..1) and files it under the tick of the shot.
    virtual void addShotKick(unsigned int tick, float unit) = 0;
    // Degrees of yaw for the aim read of `tick`: the shots of the tick before, or with kickSmooth the
    // shots of the last few ticks, each spread evenly over the smoothing window. Reading
    // does not use it up, so a replayed tick gets the same value.
    virtual float getAimKick(unsigned int tick) const = 0;
    // [CHOSEN, not recovered] Spray pattern: the sideways recoil of one shot. `pitch` and `yaw` are the
    // shot's retail samples, `unit` (0..1) decides the side. The same `yaw` comes back while the weapon
    // has neither sprayAngle nor sprayPreferredSide.
    virtual float shapeSideRecoil(float pitch, float yaw, float unit) const = 0;
};

// The active comp of this weapon object, or null when the weapon behaves as in retail: the switch is
// off, the weapon has no comp or no soldier deviation, or the holder is not a human soldier.
IWeaponRecoilDeviationComp* findVisibleDeviationComp(IObject* weapon);

class DefaultRecoilDeviationComp : public WeaponComp, public IWeaponRecoilDeviationComp
{
public:
    explicit DefaultRecoilDeviationComp(const DefaultRecoilDeviationCompTemplate* objectTemplate);
    virtual ~DefaultRecoilDeviationComp();

    virtual void addRef();
    virtual int getRef();
    virtual int release();
    virtual void* queryInterface(unsigned int iid) const;
    virtual unsigned int getInterfaceID() const;

    virtual float getSwayAmplitude() const;
    virtual float getHoldFloor() const;
    virtual float getSwayRampTime() const;
    virtual bool getHoldRemovesAll() const;
    virtual float getSpreadShare() const;
    virtual void noteShot();
    virtual void addShotKick(unsigned int tick, float unit);
    virtual float getAimKick(unsigned int tick) const;
    virtual float shapeSideRecoil(float pitch, float yaw, float unit) const;

    // The values that apply to this holder, resolved by findVisibleDeviationComp.
    void setActive(IObject* weapon, const deviation_visible::Values& values);

private:
    float amplitudeFor(float deviation) const;

    const DefaultRecoilDeviationCompTemplate* m_deviationTemplate;
    IObject* m_weapon;
    float m_maxSway;            // the global cap, degrees; 0 = none
    bool m_holdRemovesAll;
    float m_swayScale;
    float m_kickScale;
    float m_ratio;              // openbf2.sv.deviation.toRecoilRatio
    float m_kickSmooth;         // openbf2.sv.deviation.kickSmooth, seconds
    float m_sprayScale;         // openbf2.sv.deviation.sprayScale
    float m_kickRange;          // the last noted shot: the kick lies within -range..+range, degrees
    static const int kKickHistory = 32;   // ticks with a shot; more than any replay goes back
    unsigned int m_kickTicks[kKickHistory];
    float m_kicks[kKickHistory];          // degrees, summed over the shots of the tick
    int m_kickIndex;
};

class DefaultRecoilDeviationCompTemplate : public IWeaponCompTemplate, public io::IConsoleSaveable
{
public:
    DefaultRecoilDeviationCompTemplate();
    virtual ~DefaultRecoilDeviationCompTemplate();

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
    // swayPerDeviation, swayRampTime, scale and maxSway only feed an optional sway component.
    float swayPerDeviation;     // recoilDeviation.swayPerDeviation: degrees of amplitude per unit
    float kickPerFireDeviation; // recoilDeviation.kickPerFireDeviation: degrees of kick per unit of fire
    float swayRampTime;         // recoilDeviation.swayRampTime: seconds
    float scale;                // recoilDeviation.scale: this weapon's factor on the sway
    float maxSway;              // recoilDeviation.maxSway: this weapon's cap, degrees; 0 = none
    // Spray pattern ([CHOSEN, not recovered]; the layout of SoldierBasedRecoilCompTemplate stays as shipped,
    // so the fields live here). Both 0 = retail: the random left/right sample of recoilForceLeftRight.
    float sprayAngle;           // recoilDeviation.sprayAngle: degrees 0..80; sideways = climb x tan(angle); 0 = off
    float sprayPreferredSide;   // recoilDeviation.sprayPreferredSide: -1..1; -1 always -, 1 always +, 0 random 50/50

private:
    int m_refCount;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_WEAPONS_RECOILDEVIATIONCOMPONENTS_DEFAULTRECOILDEVIATIONCOMP_H
