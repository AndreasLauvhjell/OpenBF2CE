// Path:     [INFERRED] a FreeAimComponents family beside DeviationComponents.
// Contents: [CHOSEN, not recovered] the free aim values of one weapon. Retail Battlefield 2 has no
// free aim; the component and every tweak line here are this tree's own design.
//
// A weapon has free aim when its template has `ObjectTemplate.createComponent FreeAimComp`. The
// component is authored data only: it creates no runtime object, and the client reads the template
// (Game/Main/BF2FreeAim). Servers load the same tweak lines and therefore need the class too. A
// retail 1.50 image ignores the unknown component and answers each freeAim line with
// "Unknown object or method!" without stopping the script.

#ifndef GAME_OBJECTS_WEAPONS_FREEAIMCOMPONENTS_FREEAIMCOMPTEMPLATE_H
#define GAME_OBJECTS_WEAPONS_FREEAIMCOMPONENTS_FREEAIMCOMPTEMPLATE_H

#include <iosfwd>

#include "../../CompTemplateInterfaces.h"
#include "../../../../IO/Console/IConsoleSaveable.h"

namespace dice {
namespace hfe {
namespace world {

// The outline the aim is kept in, seen from the middle of the screen.
enum FreeAimShape
{
    FreeAimShape_Box     = 0,   // rectangle: each axis is limited on its own
    FreeAimShape_Ellipse = 1    // ellipse with the two limits as half axes; a circle when they match
};

// Console spelling: box, ellipse (also circle). An unknown word leaves the value unchanged.
std::ostream& operator<<(std::ostream& stream, FreeAimShape shape);
std::istream& operator>>(std::istream& stream, FreeAimShape& shape);

class FreeAimCompTemplate : public IWeaponCompTemplate, public io::IConsoleSaveable
{
public:
    FreeAimCompTemplate();
    virtual ~FreeAimCompTemplate();

    virtual void addRef();
    virtual int getRef();
    virtual int release();
    virtual void* queryInterface(unsigned int iid) const;
    virtual unsigned int getClassID() const;
    virtual unsigned int getInterfaceID();
    virtual IObjectComponent* createComponent();            // always null: data only
    virtual void objectCreated(IObject* object);
    virtual void objectDestroyed(IObject* object);
    virtual void setTemplate(IObjectTemplate* objectTemplate);
    virtual void* queryImplementation(unsigned int classId);
    virtual bool makeScript(io::IStream* stream);

    // The authored values; the console properties write them directly. The reader clamps them.
    FreeAimShape shape;     // freeAim.shape
    float yawLimit;         // freeAim.yawLimit: largest angle sideways from the middle, degrees
    float pitchLimit;       // freeAim.pitchLimit: largest angle up or down, degrees
    float zoomTime;         // freeAim.zoomTime: seconds the view takes to reach the aim when zooming
    float cameraShare;      // freeAim.cameraShare: part of the aim movement the view takes while the
                            // aim is inside the outline, 0..1. 0 keeps the view still until the edge.
    float sprintTime;       // freeAim.sprintTime: seconds the view takes to reach the aim when a
                            // sprint starts; the aim stays in the middle while the sprint lasts.
    int ads;                // freeAim.ads: free aim while zoomed. -1 by zoom step (not through
                            // scopes or fixed sight pictures), 0 never, 1 always
    float adsYawLimit;      // freeAim.adsYawLimit: zoomed half width, degrees as seen at hip view
    float adsPitchLimit;    // freeAim.adsPitchLimit: zoomed half height, the same way
    float adsCameraShare;   // freeAim.adsCameraShare: camera share while zoomed, 0..1
    float adsZoomTime;      // freeAim.adsZoomTime: seconds for the view to reach the aim when this
                            // weapon zooms with free aim; below 0 it uses zoomTime
    float adsRecoilLimit;   // freeAim.adsRecoilLimit: how far recoil kept on the weapon may take
                            // it past the zoomed box, degrees as seen at hip view; 0 the box only
    int sprintCenter;       // freeAim.sprintCenter: 1 a sprint centres the aim
    int crosshair;          // freeAim.crosshair: 1 the hip crosshair follows the aim, 0 it is hidden
    int rose;               // freeAim.rose: 1 comm roses open around the aim
    int hitIndicator;       // freeAim.hitIndicator: 1 the hit indicator follows the aim
    int hideSights;         // freeAim.hideSights: 1 fixed sight pieces are hidden at the hip
    // Where sway and recoil go, 0..1: 0 they are split like mouse movement (cameraShare), 1 they
    // stay on the weapon and the view does not follow them inside the outline.
    float swayOnWeapon;     // freeAim.swayOnWeapon: at the hip
    float recoilOnWeapon;   // freeAim.recoilOnWeapon: at the hip
    float adsSwayOnWeapon;  // freeAim.adsSwayOnWeapon: zoomed
    float adsRecoilOnWeapon;// freeAim.adsRecoilOnWeapon: zoomed
    float recoilCounter;    // freeAim.recoilCounter: 0..1, part of a mouse movement against the
                            // recoil left on the weapon that moves the weapon only
    int bipod;              // freeAim.bipod: 1 free aim stays while the bipod is deployed

private:
    int m_refCount;
};

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_WEAPONS_FREEAIMCOMPONENTS_FREEAIMCOMPTEMPLATE_H
