// [CHOSEN, not recovered] DefaultPortholeComp: the weapon component that lets a weapon be used from
// a porthole seat (see Game/Objects/Game/PortholeSeat.h). Template-only, no runtime component.
// Retail has no such component.
//
//   ObjectTemplate.createComponent DefaultPortholeComp
//   ObjectTemplate.porthole.pivotDistance 0.1
//   ObjectTemplate.porthole.flashDistance 0.4
//
// On a porthole seat (the PlayerControlObject) the same component carries one seat value instead:
//
//   ObjectTemplate.createComponent DefaultPortholeComp
//   ObjectTemplate.porthole.flashOffset 0/-0.1/0

#ifndef GAME_OBJECTS_WEAPONS_DEFAULTPORTHOLECOMPTEMPLATE_H
#define GAME_OBJECTS_WEAPONS_DEFAULTPORTHOLECOMPTEMPLATE_H

#include "../../IObjectTemplateComponent.h"
#include "../../../../Math/Vec3.h"
#include "../../../../IO/Console/IConsoleSaveable.h"

namespace dice {
namespace hfe {
namespace io { class IStream; }
namespace world {

class DefaultPortholeCompTemplate : public IObjectTemplateComponent, public io::IConsoleSaveable
{
public:
    DefaultPortholeCompTemplate();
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
    virtual ~DefaultPortholeCompTemplate();
    virtual bool  makeScript(io::IStream* stream);

    /// Metres from the eye, looking straight ahead, to the aim pivot in the port. The eye moves on
    /// a sphere of this radius around the pivot, so view and weapon turn about the port; 0 turns
    /// them about the eye. Limited to 0..1.5, default 0.1.
    void  setPivotDistance(float distance);
    float getPivotDistance() const { return m_pivotDistance; }

    /// Metres straight out from the pivot to the fixed point where other players see the muzzle
    /// effects; the effects point along the aim. Limited to 0..1.5, default 0.4.
    void  setFlashDistance(float distance);
    float getFlashDistance() const { return m_flashDistance; }

    /// Seat value: metres (right, up, forward in the port camera's frame) added to the point where
    /// other players see the muzzle effects. Moves only the third-person muzzle point, never the
    /// eye, the aim or the shots. Each axis limited to -1.5..1.5, default 0/0/0.
    void  setFlashOffset(const Math::Vec3& offset);
    const Math::Vec3& getFlashOffset() const { return m_flashOffset; }

    /// True while at least one loaded template carries this component. Porthole seats exist only
    /// then; with data that never uses it, APC seats keep their retail firing port gun.
    static bool isAnyLoaded() { return s_loaded > 0; }

private:
    static int s_loaded;

    int   m_refCount;
    float m_pivotDistance;
    float m_flashDistance;
    Math::Vec3 m_flashOffset;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_WEAPONS_DEFAULTPORTHOLECOMPTEMPLATE_H
