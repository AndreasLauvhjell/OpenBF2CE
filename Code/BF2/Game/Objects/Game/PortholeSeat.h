// Porthole seats: APC firing port positions where the occupant fires their own weapon.
// [CHOSEN, not recovered] Retail gives each of these seats its own camera and firing port gun. Here
// the seat keeps neither, so it behaves as a retail open seat (a position without own cameras):
// the engine, the network code and the bots then use the soldier's own armament. What an open seat
// does not provide is added by the functions below: the soldier is placed behind the port, limited
// to the port camera's rotation range, hidden and protected inside the hull, and may hold only
// weapons that carry the component DefaultPortholeComp. When no loaded template carries it, APC
// seats stay retail. Server and client must both run this code with the same weapon data.

#ifndef GAME_OBJECTS_GAME_PORTHOLESEAT_H
#define GAME_OBJECTS_GAME_PORTHOLESEAT_H

#include "../IObject.h"
#include "../IObjectTemplate.h"
#include "../../../Core/Ids.h"
#include "../../../Math/Mat4.h"
#include "../../../Math/Vec3.h"
#include "../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"
#include "../Weapons/PortholeComponents/DefaultPortholeCompTemplate.h"

namespace dice {
namespace hfe {
namespace world {

class ICameraObject;

/// The DefaultPortholeComp of `weapon`'s template, or null. Null input returns null.
inline const DefaultPortholeCompTemplate* getPortholeComp(const IObject* weapon)
{
    IObjectTemplate* const objectTemplate =
        weapon ? const_cast<IObjectTemplate*>(weapon->getTemplate()) : 0;
    return objectTemplate ? static_cast<const DefaultPortholeCompTemplate*>(
                                objectTemplate->queryComponent(IID_IPortholeCompTemplate))
                          : 0;
}

/// The DefaultPortholeComp of a porthole seat's own template (seat values such as the muzzle
/// offset), or null. Null input returns null.
inline const DefaultPortholeCompTemplate* getPortholeSeatComp(const IPlayerControlObject* seat)
{
    const IObject* const object =
        seat ? static_cast<const IObject*>(seat->queryInterface(IID_IObject)) : 0;
    return getPortholeComp(object);
}

/// True when a porthole occupant may hold `weapon`.
inline bool isPortholeWeapon(const IObject* weapon) { return getPortholeComp(weapon) != 0; }

/// Returns the port camera when `seat` is a child position whose weapons are all firing port guns
/// (template name contains "firingport") and some loaded weapon template carries
/// DefaultPortholeComp, else null. The seat's children must already exist.
ICameraObject* findPortholeCamera(IObject* seat);

/// Returns the porthole seat that `occupant` is attached to, or null. Null input returns null.
inline IPlayerControlObject* getPortholeSeatOf(const IObject* occupant)
{
    IObject* const parent = occupant ? occupant->getParent() : 0;
    if (!parent)
        return 0;
    IPlayerControlObject* const seat = static_cast<IPlayerControlObject*>(
        parent->queryInterface(IID_IPlayerControlObject));
    return seat && seat->getPortholeCamera() ? seat : 0;
}

/// True when `object` is a soldier sitting in a porthole seat.
inline bool isPortholeOccupant(const IObject* object)
{
    return object && object->getTemplate()
        && object->getTemplate()->getClassID() == CID_SoldierTemplate
        && getPortholeSeatOf(object);
}

/// The soldier's transform relative to the seat: oriented as the port camera and placed so that
/// the eye point `eye` (soldier space) is at the camera position. `seat` must be a porthole seat.
Mat4 getPortholeSoldierTransform(const IPlayerControlObject* seat, const Vec3& eye);

#if !DEDICATED
/// Client only; call on every update of the local player's soldier. Shows the porthole vehicle's
/// inside geometry while `inside` (first-person view) and its outside geometry otherwise. `seat` is
/// the soldier's porthole seat, or null when the soldier is in none.
void updatePortholeGeometry(const IPlayerControlObject* seat, bool inside);
#endif

/// Reads the port camera's rotation limits in degrees (x yaw, y pitch). Returns false, leaving the
/// outputs untouched, when the seat has no rotational camera template.
bool getPortholeLookLimits(const IPlayerControlObject* seat, Vec3& minRotation, Vec3& maxRotation);

} // namespace world
} // namespace hfe
} // namespace dice

#endif // GAME_OBJECTS_GAME_PORTHOLESEAT_H
