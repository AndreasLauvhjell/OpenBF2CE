// [CHOSEN, not recovered] Suppression template components. Template data only, no runtime component.
// Retail has neither component.
//
// Projectile template (without the component a projectile never suppresses):
//   ObjectTemplate.createComponent ProjectileSuppressionComp
//   ObjectTemplate.suppression.nearMiss 15
//   ObjectTemplate.suppression.explosion 60
//   ObjectTemplate.suppression.explosionHold 3.0
//
// Kit template, or the soldier template (without the component the defaults apply):
//   ObjectTemplate.createComponent SuppressionMeterComp
//   ObjectTemplate.suppressionMeter.size 100
//   ObjectTemplate.suppressionMeter.lockTime 1.0
//   ObjectTemplate.suppressionMeter.reductionPerSecond 20

#ifndef GAME_OBJECTS_SUPPRESSIONCOMPTEMPLATES_H
#define GAME_OBJECTS_SUPPRESSIONCOMPTEMPLATES_H

#include "IObjectTemplateComponent.h"
#include "../../IO/Console/IConsoleSaveable.h"

namespace dice {
namespace hfe {
namespace io { class IStream; }
namespace world {

/// How much a projectile suppresses an enemy soldier.
class ProjectileSuppressionCompTemplate : public IObjectTemplateComponent, public io::IConsoleSaveable
{
public:
    ProjectileSuppressionCompTemplate();
    virtual void  addRef();
    virtual int   getRef();
    virtual int   release();
    virtual void* queryInterface(unsigned int iid) const;
    virtual unsigned int getClassID() const;
    virtual unsigned int getInterfaceID();
    virtual IObjectComponent* createComponent();
    virtual void  objectCreated(IObject*);
    virtual void  objectDestroyed(IObject*);
    virtual void  setTemplate(IObjectTemplate*);
    virtual void* queryImplementation(unsigned int cid);
    virtual ~ProjectileSuppressionCompTemplate();
    virtual bool  makeScript(io::IStream* stream);

    /// Meter units added when the projectile passes close by. Not negative, default 0.
    void  setNearMiss(float amount);
    float getNearMiss() const { return m_nearMiss; }

    /// Meter units added by an explosion at distance 0; falls linearly to 0 at the explosion radius.
    /// Not negative, default 0.
    void  setExplosion(float amount);
    float getExplosion() const { return m_explosion; }

    /// Seconds an explosion gain is held at least, even when the meter's lock time is shorter.
    /// Not negative, default 3.
    void  setExplosionHold(float seconds);
    float getExplosionHold() const { return m_explosionHold; }

    static const float kDefaultExplosionHold;

private:
    int   m_refCount;
    float m_nearMiss;
    float m_explosion;
    float m_explosionHold;
};

/// The suppression meter of a kit (or of a soldier without a kit meter).
class SuppressionMeterCompTemplate : public IObjectTemplateComponent, public io::IConsoleSaveable
{
public:
    SuppressionMeterCompTemplate();
    virtual void  addRef();
    virtual int   getRef();
    virtual int   release();
    virtual void* queryInterface(unsigned int iid) const;
    virtual unsigned int getClassID() const;
    virtual unsigned int getInterfaceID();
    virtual IObjectComponent* createComponent();
    virtual void  objectCreated(IObject*);
    virtual void  objectDestroyed(IObject*);
    virtual void  setTemplate(IObjectTemplate*);
    virtual void* queryImplementation(unsigned int cid);
    virtual ~SuppressionMeterCompTemplate();
    virtual bool  makeScript(io::IStream* stream);

    /// Meter size: the level at which the effect is at full strength. At least 1, default 100.
    void  setSize(float size);
    float getSize() const { return m_size; }

    /// Seconds the level is held after the latest gain. Not negative, default 1.
    void  setLockTime(float seconds);
    float getLockTime() const { return m_lockTime; }

    /// Meter units removed per second after the lock time. Not negative, default 20.
    void setReductionPerSecond(int units);
    int  getReductionPerSecond() const { return m_reductionPerSecond; }

    static const float kDefaultSize;
    static const float kDefaultLockTime;
    static const int   kDefaultReductionPerSecond;

private:
    int   m_refCount;
    float m_size;
    float m_lockTime;
    int   m_reductionPerSecond;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_SUPPRESSIONCOMPTEMPLATES_H
