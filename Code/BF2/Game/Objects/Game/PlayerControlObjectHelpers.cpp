// Hierarchy helpers for vehicle cameras, weapons, input targets and entry points.
// [CHOSEN, not recovered] File split; traversal preserves breadth-first, left-to-right order where required.

#include "PlayerControlObject.h"
#include "PortholeSeat.h"
#include "PlayerControlObjectUtils.h"
#include "../../../Physics/SoldierContactArithmetic.h"
#include "../ICameraObject.h"
#include "../Base/Camera.h"                             // porthole seats: changeSubGeometry
#include "../RotationalBundleTemplate.h"            // the port camera's rotation limits

#include <cctype>
#include <list>
#include <string>

#include "../../../Core/Ids.h"
#include "../ObjectLayoutAccess.h"                // the +0x2C sibling link and +0x14 template
#include "../ObjectTemplate.h"                    // getClassID on the read template

// BFfindEntryPoint
#include "EntryPoint.h"                                   // the -0x138 downcast + this file's decl
#include "../IEntryPointObject.h"                         // the interface the grid hits answer
#include "../IPlayer.h"                                   // getIsAIPlayer (+0x64) / getId (+0x54)
#include "../IObject.h"                                   // getRootParent / checkIfRayHitAnyObject
#include "../TemplateLeaves.h"                            // EntryPointTemplate::m_entryRadius +0x164
#include "../GameLogicComp/IArmorGLComp.h"                 // isDestroyed (+0x54)
#include "../../../Scene/Object/ObjectManager.h"           // objectManager + the two grid queries
#include "../../../Scene/Object/ObjectPredicator.h"        // ObjectFlagPredicator(0x200)
#include "../../../AI/AIInterface/SingletonServer.h"       // BFSingletonServer::m_iaiPlayerCourier
#include "../../../AI/AIInterface/IAIPlayerCourier.h"      // ds:0x8AC35A0 +0x08 - the bot's order
#include <cmath>                                           // the distance
#include <cstdio>                                          // [TEMP] BF2_ENTRY_TRACE
#include <cstdlib>                                         // [TEMP] BF2_ENTRY_TRACE
#include "../../../Physics/PlayerControlMotionArithmetic.h"
#include <vector>

#if defined(_MSC_VER)
#  define BF2_PCOH_VCALL __thiscall
#else
#  define BF2_PCOH_VCALL
#endif

namespace dice {
namespace hfe {

namespace world {

namespace {

typedef object_detail::LayoutAccess L;

inline IObject* siblingOf(IObject* o) { return const_cast<IObject*>(o->getSibling()); }
inline IObject* childOf(IObject* o)   { return const_cast<IObject*>(o->getChild()); }

// Typed interface queries for hierarchy traversal.
inline IPlayerControlObject* pcoOf(IObject* o)
{ return static_cast<IPlayerControlObject*>(o->queryInterface(world::IID_IPlayerControlObject)); }
inline ICameraObject* cameraOf(IObject* o)
{ return static_cast<ICameraObject*>(o->queryInterface(world::IID_ICameraObject)); }
inline IObject* objectOf(IPlayerControlObject* pco)
{ return static_cast<IObject*>(pco->queryInterface(world::IID_IObject)); }   // ipco +0x0C, as the ELF

} // namespace

// ELF 0x081A2CE0: scan sibling chains and queue child-chain heads, including null heads.
IObject* getEntryPoint(IPlayerControlObject* pco)
{
    std::list<IObject*> work;
    IObject* object = objectOf(pco)->getChild();
    while (object || !work.empty())
    {
        if (!object)
        {
            object = work.front();
            work.pop_front();
            continue;
        }
        if (object->queryInterface(IID_IEntryPointObject))
            return object;
        if (!object->queryInterface(IID_IPlayerControlObject))
            work.push_back(object->getChild());
        object = L::sibling(object);
    }
    return 0;
}

// ELF 0x081A2EE0: armor must exist here, unlike BFfindPlayerControlObject.
IPlayerControlObject* validateBFEntryPoint(IObject* object, const Vec3& position,
                                          float radius, bool useEntryPointRadius)
{
    IPlayerControlObject* pco = 0;
    for (IObject* node = object; node; node = L::parent(node))
    {
        pco = pcoOf(node);
        if (pco) break;
    }
    if (!pco || pco->isOccupied()) return 0;

    IArmorGLComp* armor = 0;
    for (IObject* node = object; node; node = L::parent(node))
    {
        armor = static_cast<IArmorGLComp*>(L::armorComponent(node));
        if (armor) break;
    }
    if (!armor || armor->isDestroyed()) return 0;

    IObject* entry = getEntryPoint(pco);
    if (!entry || L::objectTemplate(entry)->getClassID() != CID_EntryPointTemplate) return 0;
    if (useEntryPointRadius)
        radius = static_cast<const EntryPointTemplate*>(L::objectTemplate(entry))->m_entryRadius;
    const Vec3& absolute = object->getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
    const auto delta=soldier_contact_arithmetic::difference(absolute,position);
    if (bf2x87::greaterEqual(bf2x87::mul(bf2x87::wide(radius),bf2x87::wide(radius)),
                            soldier_contact_arithmetic::squaredXYZ(delta)))
#else
    Vec3 delta = {absolute.x - position.x, absolute.y - position.y, absolute.z - position.z};
    if (delta.x * delta.x + delta.y * delta.y + delta.z * delta.z <= radius * radius)
#endif
        return pco;
    return 0;
}

// ELF 0x081A3610: both grid results are copied before testing candidate objects.
IPlayerControlObject* BFfindPlayerControlObject(const Vec3& position, float radius, IPlayer* player)
{
    if (player && player->getIsAIPlayer())
    {
        radius = 15.0f;
        static_cast<ai::IAIPlayerCourier*>(ai::BFSingletonServer::m_iaiPlayerCourier)
            ->getRequestedVehicle(player->getId()); // The shipped function discards this result.
    }
    std::vector<IObject*>& scratch = objectManager->getObjectTempVector();
    scratch.erase(scratch.begin(), scratch.end());
    IPlayerControlObject* best = 0;
    IPlayerControlObject* alternate = 0;
    float bestDistance = 100000.0f;
    float alternateDistance = 100000.0f;
    ObjectFlagPredicator predicator(0x200);
    std::vector<IObject*> objects;
    objectManager->getObjectsFromGrid(position, radius, scratch, &predicator);
    for (unsigned int i = 0; i < scratch.size(); ++i) objects.push_back(scratch[i]);
    objectManager->getNoCollisionObjectsFromGrid(position, radius, scratch, &predicator);
    for (unsigned int i = 0; i < scratch.size(); ++i) objects.push_back(scratch[i]);

    for (std::vector<IObject*>::iterator it = objects.begin(); it != objects.end(); ++it)
    {
        IObject* object = *it;
        const Vec3& absolute = object->getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
        // ELF 081A37CB..081A3839: stored delta copies are not reloaded for length.
        const float distance=bf2x87::store(drag_arithmetic::root(
            soldier_contact_arithmetic::squaredXYZ(
                soldier_contact_arithmetic::difference(absolute,position))));
#else
        Vec3 delta = {absolute.x - position.x, absolute.y - position.y, absolute.z - position.z};
        const float distance = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
#endif
        if (distance > radius || distance > bestDistance) continue;

        IArmorGLComp* armor = 0;
        for (IObject* node = object; node; node = L::parent(node))
        {
            armor = static_cast<IArmorGLComp*>(L::armorComponent(node));
            if (armor) break;
        }
        if (armor && armor->isDestroyed()) continue;
        IObject* root = getRootParent(object ? static_cast<IObject*>(
            object->queryInterface(IID_IObject)) : 0);
        IPlayerControlObject* owner = 0;
        for (IObject* node = root; node; node = L::parent(node))
        {
            owner = pcoOf(node);
            if (owner) break;
        }
        if (!owner) continue;

        std::map<int, IPlayerControlObject*>* seats = owner->getPcos();
        for (std::map<int, IPlayerControlObject*>::iterator seat = seats->begin();
             seat != seats->end(); ++seat)
        {
            IPlayerControlObject* candidate = seat->second;
            if (!candidate->isOccupied())
            {
                best = candidate;
                bestDistance = distance;
                break;
            }
            if (candidate->getOccupingPlayer()->getIsAIPlayer() && distance < alternateDistance)
            {
                alternate = candidate;
                alternateDistance = distance;
            }
        }
    }
    return best ? best : alternate;
}

// findPlayerControlObjects - 0x81A1C60, 463 B. Every IPlayerControlObject in the subtree
// (root included), keyed by its pcoId. insert_unique: a duplicate id keeps the first found.
// BF2.exe 0x005AA510; dedicated PE 0x00554830; ELF 0x081A1C60.
void findPlayerControlObjects(IObject* root, std::map<int, IPlayerControlObject*>& out)
{
    if (!root)
        return;
    std::list<IObject*> work;
    work.push_back(root);
    if (IPlayerControlObject* pco = pcoOf(root))
        out.insert(std::make_pair(pco->getPcoId(), pco));

    while (!work.empty())
    {
        IObject* node = work.front();
        work.pop_front();
        for (IObject* child = childOf(node); child; child = siblingOf(child))
        {
            if (IPlayerControlObject* pco = pcoOf(child))
                out.insert(std::make_pair(pco->getPcoId(), pco));
            work.push_back(child);
        }
    }
}

// findSpawnPoints - 0x81200E0, 485 B. Every object in the subtree answering ISpawnPoint - and
// only objects with a template (the +0x14 test) qualify, root included.
void findSpawnPoints(IObject* root, std::vector<IObject*>& out)
{
    if (!root)
        return;
    std::list<IObject*> work;
    work.push_back(root);
    if (L::objectTemplate(root) && root->queryInterface(IID_ISpawnPoint))
        out.push_back(root);

    while (!work.empty())
    {
        IObject* node = work.front();
        work.pop_front();
        for (IObject* child = childOf(node); child; child = siblingOf(child))
        {
            if (L::objectTemplate(child) && child->queryInterface(IID_ISpawnPoint))
                out.push_back(child);
            work.push_back(child);
        }
    }
}

// Preserves authored PCO IDs, assigning each unnumbered position the lowest unused ID in BFS order.
void postInitPcoId(IObject* root)
{
    if (!root)
        return;
    std::list<IObject*> work;
    std::list<IPlayerControlObject*> pending;
    std::map<int, IPlayerControlObject*> byId;
    work.push_back(root);

    if (IPlayerControlObject* pco = pcoOf(root))
    {
        const int id = pco->getPcoId();
        if (id == -1) pending.push_back(pco);
        else          byId.insert(std::make_pair(id, pco));
    }
    while (!work.empty())
    {
        IObject* node = work.front();
        work.pop_front();
        for (IObject* child = childOf(node); child; child = siblingOf(child))
        {
            if (IPlayerControlObject* pco = pcoOf(child))
            {
                const int id = pco->getPcoId();
                if (id == -1) pending.push_back(pco);
                else          byId.insert(std::make_pair(id, pco));
            }
            work.push_back(child);
        }
    }

    // pass 2: the probe. `candidate` climbs monotonically across the whole pending list, as the
    // ELF's single counter does (it is NOT reset per pending entry).
    int candidate = 0;
    while (!pending.empty())
    {
        if (byId.find(candidate) == byId.end())
        {
            IPlayerControlObject* pco = pending.front();
            pending.pop_front();
            pco->setPcoId(candidate);
            byId.insert(std::make_pair(pco->getPcoId(), pco));
        }
        ++candidate;
    }
}

// Collects cameras breadth-first for the requested player-control id.
// Unnamed cameras receive descending negative ids; the first camera for a duplicate id wins.

void findCameras(IObject* root, int pcoId, std::map<int, ICameraObject*>& out)
{
    if (!root)
        return;
    std::list<IObject*> work;
    work.push_back(root);
    int nextUnnumbered = -1;

    if (ICameraObject* cam = cameraOf(root))
    {
        if (cam->getPcoId() == pcoId)
        {
            if (cam->getCameraId())
                out.insert(std::make_pair(cam->getCameraId(), cam));
            else
            {
                cam->setCameraId(-1);
                out.insert(std::make_pair(-1, cam));
                nextUnnumbered = -2;
            }
        }
    }
    while (!work.empty())
    {
        IObject* node = work.front();
        work.pop_front();
        for (IObject* child = childOf(node); child; child = siblingOf(child))
        {
            if (ICameraObject* cam = cameraOf(child))
            {
                if (cam->getPcoId() == pcoId)
                {
                    if (cam->getCameraId())
                        out.insert(std::make_pair(cam->getCameraId(), cam));
                    else
                    {
                        cam->setCameraId(nextUnnumbered);
                        out.insert(std::make_pair(nextUnnumbered, cam));
                        --nextUnnumbered;
                    }
                }
            }
            work.push_back(child);
        }
    }
}

// Collects each seat's cameras and selects the first camera from its effective camera map.
void postInitCameras(IObject* root)
{
    std::map<int, IPlayerControlObject*> pcos;
    findPlayerControlObjects(root, pcos);
    for (std::map<int, IPlayerControlObject*>::iterator it = pcos.begin(); it != pcos.end(); ++it)
    {
        IPlayerControlObject* pcoInterface = it->second;
        if (pcoInterface->getPortholeCamera())          // [CHOSEN, not recovered] no own cameras
            continue;
        IObject* pcoObject = objectOf(pcoInterface);                      // ipco +0x0C qi(IID_IObject)
        std::map<int, ICameraObject*>* ownCameras = pcoInterface->getOwnCameras();   // +0x3C
        findCameras(pcoObject, pcoInterface->getPcoId(), *ownCameras);

        std::map<int, ICameraObject*>* cameras = pcoInterface->getCameras();   // +0x38 - never null
        if (!cameras->empty())
        {
            ICameraObject* firstCamera = cameras->begin()->second;        // header->left = leftmost
            pcoInterface->setActiveCamera(firstCamera->getCameraId());    // +0x48 <- +0x2C
        }
    }
}

// Collects child weapons recursively, stopping at nested player-control objects.
void internalCollect(IPlayerControlObject* pco, IObject* child)
{
    if (!child->queryInterface(IID_IObject))
        return;
    if (child->queryInterface(IID_IWeaponObject))
    {
        pco->addWeapon(child);                                                  // ipco +0x68
        return;
    }
    if (child->queryInterface(IID_IPlayerControlObject))
        return;
    for (IObject* c = childOf(child); c; c = siblingOf(c))
        internalCollect(pco, c);
}

void collectWeapons(IPlayerControlObject* pco)
{
    IObject* self = objectOf(pco);                                     // ipco +0x0C qi(IID_IObject)
    for (IObject* child = childOf(self); child; child = siblingOf(child))
        internalCollect(pco, child);
}

// findObjectHavingTemplateId - 0x8197AF0, 84 B. Depth-first, sibling-iterative: this node, then
// its subtree, then its siblings; the first object whose template id matches. Note the parameter
// is the template's ID (an unsigned), compared against getId() (template vcall +0x44).
IObject* findObjectHavingTemplateId(IObject* node, unsigned int templateId)
{
    while (node)
    {
        const IObjectTemplate* t = L::objectTemplate(node);
        if (t && t->getId() == templateId)
            return node;
        if (IObject* found = findObjectHavingTemplateId(childOf(node), templateId))
            return found;
        node = siblingOf(node);
    }
    return 0;
}


// Finds camera, wing, engine, force, floating and rotational input targets breadth-first.
// Nested player-control objects bound traversal; the root-match flag may stop at the root.
namespace {
inline bool isInputDrivenTemplate(IObject* o)
{
    if (!L::objectTemplate(o)) return false;
    // BF2.exe 0x5AA1F6..0x5AA253 / dedicated 0x554516..0x554573 /
    // ELF 0x81A1986..0x81A1A16 re-read the template and call getClassID for
    // each comparison, stopping at the first match.
    const auto classId = [&]() {
        return static_cast<const ObjectTemplate*>(L::objectTemplate(o))->getClassID();
    };
    return classId() == CID_CameraTemplate || classId() == CID_WingTemplate ||
           classId() == CID_EngineTemplate || classId() == CID_ForceObjectTemplate ||
           classId() == CID_FloatingBundleTemplate || classId() == CID_RotationalBundleTemplate;
}
} // namespace

// BF2.exe 0x005AA1D0; bf2_w32ded.exe 0x005544F0; ELF 0x081A1960.
void findPlayerInputObjects(IObject* root, std::list<IObject*>& out, bool stopAtMatchingRoot)
{
    if (!root)
        return;
    std::list<IObject*> work;
    if (isInputDrivenTemplate(root))
    {
        out.push_back(root);
        if (stopAtMatchingRoot)
            return;
    }
    work.push_back(root);

    while (!work.empty())
    {
        IObject* node = work.front();
        work.pop_front();
        for (IObject* child = childOf(node); child; child = siblingOf(child))
        {
            if (isInputDrivenTemplate(child))
            {
                out.push_back(child);
                work.push_back(child);
            }
            else if (!child->queryInterface(world::IID_IPlayerControlObject))
            {
                work.push_back(child);               // plain part: descend, do not collect
            }
            // nested PCO: boundary
        }
    }
}


// Returns the closest usable entry point matching the requested template, or null.
// Filters by distance, armor, team and line of sight, preferring empty seats over bot occupants.
// AI entry uses its own radius and vehicle rules.
#if !defined(_WIN32)
// [TEMP] BF2_ENTRY_TRACE=1: the per-candidate gate results (vehicle-entry diagnosis, no behaviour).
// [RETIRE-WHEN: vehicle-entry-diagnosed]
static bool epTraceArmed()
{
    static const bool armed = std::getenv("BF2_ENTRY_TRACE") != 0;
    return armed;
}
#define BF2_EP_TRACE(...) do { if (epTraceArmed() && player && !player->getIsAIPlayer()) { \
    std::fprintf(stderr, "[ENTRY]   " __VA_ARGS__); std::fputc('\n', stderr); std::fflush(stderr); } } while (0)
#else
#define BF2_EP_TRACE(...) do { } while (0)
#endif

IPlayerControlObject* BFfindEntryPoint(const Vec3& position, float radius, int team,
                                       IPlayer* player, bool useEntryPointRadius,
                                       bool acceptAiOccupied, bool requireLineOfSight)
{
    bool     isAI               = false;
    IObject* aiRequestedVehicle = 0;

    if (player && player->getIsAIPlayer())                          // IPlayer +0x64
    {
        radius              = 15.0f;                                // flt_888D944 overrides the caller
        isAI                = true;
        useEntryPointRadius = false;
        // no null check on the singleton, as shipped.
        aiRequestedVehicle = static_cast<ai::IAIPlayerCourier*>(
            ai::BFSingletonServer::m_iaiPlayerCourier)
                ->getRequestedVehicle(player->getId());             // ds:0x8AC35A0 +0x08 / IPlayer +0x54
    }

    // the two grid passes, copied out of the manager's shared scratch vector
    std::vector<IObject*>& scratch = objectManager->getObjectTempVector();          // +0xA8
    scratch.erase(scratch.begin(), scratch.end());                                  // retail's clear()

    IPlayerControlObject* best     = 0;
    float                 bestDist = 100000.0f;                                     // flt_888F0AC
    IPlayerControlObject* alternate     = 0;
    float                 alternateDist = 100000.0f;

    ObjectFlagPredicator predicator(0x200);
    std::vector<IObject*> candidates;

    objectManager->getObjectsFromGrid(position, radius, scratch, &predicator);            // +0x40
    for (unsigned int i = 0; i < scratch.size(); ++i)
        candidates.push_back(scratch[i]);

    objectManager->getNoCollisionObjectsFromGrid(position, radius, scratch, &predicator); // +0x44
    for (unsigned int i = 0; i < scratch.size(); ++i)
        candidates.push_back(scratch[i]);

    BF2_EP_TRACE("grid: %u objects within %.1f m", (unsigned int) candidates.size(), (double) radius);
    for (unsigned int c = 0; c < candidates.size(); ++c)
    {
        IObject* const object = candidates[c];

        IEntryPointObject* const entryPointObject = static_cast<IEntryPointObject*>(
            object->queryInterface(IID_IEntryPointObject));                          // +0x0C
        if (!entryPointObject)
            continue;
        if (L::objectTemplate(object)->getClassID() != CID_EntryPointTemplate)        // raw +0x14
            continue;

        // the -0x138 downcast the ELF compiles: IEntryPointObject is EntryPoint's second base.
        IPlayerControlObject* const vehicle =
            static_cast<EntryPoint*>(entryPointObject)->getLinkedPlayerControlObject();  // +0x18C
        if (!vehicle)
            continue;

        // gate 3/4: how far away is it
#if DEDICATED && !defined(_MSC_VER)
        const Vec3& absolute = object->getAbsolutePosition();                        // +0x6C
#endif
        Vec3 from;
        from.x = position.x; from.y = position.y; from.z = position.z;
#if !DEDICATED || defined(_MSC_VER)
        const Vec3& absolute = object->getAbsolutePosition();
#endif
        Vec3 to;
        to.x = absolute.x; to.y = absolute.y; to.z = absolute.z;
#if DEDICATED && !defined(_MSC_VER)
        // ELF 081A32EC..081A3358: the differences and squared sum stay live
        // until FSQRT; its binary32 copy is used by every distance gate.
        const float distance=bf2x87::store(drag_arithmetic::root(player_control_motion_arithmetic::distanceSquared(from,to)));
#else
        Vec3 delta;
        delta.x = to.x - from.x;
        delta.y = to.y - from.y;
        delta.z = to.z - from.z;
        const float distance =
            std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
#endif

        if (useEntryPointRadius)
        {
            // the field is read RAW in both ports (0x81A35AE: `fld dword ptr [eax+164h]`);
            // EntryPointTemplate has no getter symbol of its own.
            BF2_EP_TRACE("entry point %p at %.1f/%.1f/%.1f dist %.2f entryRadius %.2f", (void*) object,
                         (double) to.x, (double) to.y, (double) to.z, (double) distance,
                         (double) static_cast<const EntryPointTemplate*>(L::objectTemplate(object))->m_entryRadius);
            if (distance > static_cast<const EntryPointTemplate*>(
                               L::objectTemplate(object))->m_entryRadius)             // +0x164
                continue;
        }
        else if (distance > radius)
        {
            continue;
        }
        if (distance > bestDist)
            continue;

        // gate 5: the nearest armour up the parent chain must not be destroyed
        IArmorGLComp* armor = 0;
        for (IObject* node = object; node; node = L::parent(node))                   // +0x28
        {
            armor = static_cast<IArmorGLComp*>(L::armorComponent(node));             // +0x3C
            if (armor)
                break;
        }
        if (armor && armor->isDestroyed())                                           // +0x54
        {
            BF2_EP_TRACE("  refused: destroyed");
            continue;
        }

        // gate 6: whose vehicle is it
        // the `vehicle ?` test is redundant - it was proved non-null above - but retail compiles
        // it (0x81A33CC), so it is kept.
        IObject* const root = getRootParent(
            vehicle ? static_cast<IObject*>(vehicle->queryInterface(IID_IObject)) : 0);

        IPlayerControlObject* owner = 0;
        for (IObject* node = root; node; node = L::parent(node))                     // +0x28
        {
            owner = static_cast<IPlayerControlObject*>(
                node->queryInterface(IID_IPlayerControlObject));                     // +0x0C
            if (owner)
                break;
        }
        // NO NULL guard ON `owner`, as shipped - see the header block.
        if (team != owner->getTeam() && owner->getTeam() != 0)                       // +0x98 twice
        {
            BF2_EP_TRACE("  refused: team %d != owner team %d", team, owner->getTeam());
            continue;
        }

        // gate 7: can the player actually see it
        if (!isAI && requireLineOfSight)
        {
            const Vec3& target = object->getAbsolutePosition();                      // +0x6C again
            Vec3 rayTo;
            rayTo.x = target.x; rayTo.y = target.y; rayTo.z = target.z;
            Vec3 rayFrom;
            rayFrom.x = position.x; rayFrom.y = position.y; rayFrom.z = position.z;
            if (checkIfRayHitAnyObject(rayFrom, rayTo, root, true))    // ; object-line LOS live
            {
                BF2_EP_TRACE("  refused: line of sight");
                continue;
            }
        }

        // the seat sweep
        std::map<int, IPlayerControlObject*>* const seats = vehicle->getPcos();       // +0x60
        for (std::map<int, IPlayerControlObject*>::iterator seat = seats->begin();
             seat != seats->end(); ++seat)
        {
            IPlayerControlObject* const candidate = seat->second;

            if (aiRequestedVehicle &&
                aiRequestedVehicle != candidate->queryInterface(IID_IObject))         // +0x0C
                continue;

            BF2_EP_TRACE("  seat %d occupied=%d", seat->first, candidate->isOccupied() ? 1 : 0);
            if (!candidate->isOccupied())                                             // +0x18
            {
                best     = candidate;
                bestDist = distance;
                break;                        // the seat loop only; candidates keep coming
            }

            if (!isAI && acceptAiOccupied)
            {
                // getOccupingPlayer() is dereferenced unguarded (dice's spelling), guarded only
                // by the isOccupied() above.
                if (candidate->getOccupingPlayer()->getIsAIPlayer() &&                // +0x10 +0x64
                    alternateDist > distance)
                {
                    alternate     = candidate;
                    alternateDist = distance;
                }
            }
        }
    }

    return best ? best : alternate;
}

// [CHOSEN, not recovered] Porthole seats; the contracts are in PortholeSeat.h.
namespace {

std::string lowerCase(const std::string& text)
{
    std::string lower(text);
    for (std::string::size_type i = 0; i < lower.size(); ++i)
        lower[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(lower[i])));
    return lower;
}

bool isFiringPortName(const std::string& name)
{
    return lowerCase(name).find("firingport") != std::string::npos;
}

// Caps on the port camera's rotation range, by the template name of the vehicle (lower case).
// The LAV-25's port cameras allow 35 and 25 degrees, but its ports are as narrow as the BTR-90's,
// so aim beyond 30 and 20 degrees points into the hull.
struct PortholeLimitCap
{
    const char* vehicle;
    float yaw;
    float pitch;
};
const PortholeLimitCap kPortholeLimitCaps[] = { { "usapc_lav25", 30.0f, 20.0f } };

// Walks a seat's parts, stopping at nested positions. Returns false at the first other weapon.
bool scanPortholeParts(IObject* part, ICameraObject*& camera, int& portGuns)
{
    if (pcoOf(part))
        return true;
    if (part->queryInterface(IID_IWeaponObject))
    {
        if (!isFiringPortName(part->getTemplate()->getName()))
            return false;
        ++portGuns;
        return true;
    }
    if (!camera && part->getTemplate()->getClassID() == CID_CameraTemplate)
        camera = cameraOf(part);
    for (IObject* child = childOf(part); child; child = siblingOf(child))
    {
        if (!scanPortholeParts(child, camera, portGuns))
            return false;
    }
    return true;
}

} // namespace

ICameraObject* findPortholeCamera(IObject* seat)
{
    if (!seat || !seat->getParent() || !DefaultPortholeCompTemplate::isAnyLoaded())
        return 0;
    ICameraObject* camera = 0;
    int portGuns = 0;
    for (IObject* child = childOf(seat); child; child = siblingOf(child))
    {
        if (!scanPortholeParts(child, camera, portGuns))
            return 0;
    }
    return portGuns > 0 ? camera : 0;
}

Mat4 getPortholeSoldierTransform(const IPlayerControlObject* seat, const Vec3& eye)
{
    const IObject* const seatObject =
        static_cast<const IObject*>(seat->queryInterface(IID_IObject));
    IObject* const camera = static_cast<IObject*>(
        seat->getPortholeCamera()->queryInterface(IID_IObject));

    // The camera relative to the seat, through any gun base between them.
    Mat4 transform = camera->getRelativeTransformation();
    for (IObject* part = camera->getParent(); part && part != seatObject; part = part->getParent())
    {
        Mat4 combined = Mat4::getIdentity();
        combined.mult(transform, part->getRelativeTransformation());
        transform = combined;
    }

    for (int axis = 0; axis < 3; ++axis)
    {
        transform.m[12 + axis] -= eye.x * transform.m[axis] + eye.y * transform.m[4 + axis]
                                + eye.z * transform.m[8 + axis];
    }
    return transform;
}

#if !DEDICATED
void updatePortholeGeometry(const IPlayerControlObject* seat, bool inside)
{
    // One local player, so one remembered state. It is cleared whenever the soldier is in no
    // porthole seat, so every new stay applies its view once.
    static const IPlayerControlObject* shownSeat = 0;
    static bool shownInside = true;
    if (seat && (seat != shownSeat || inside != shownInside))
        static_cast<Camera*>(seat->getPortholeCamera())->changeSubGeometry(0, inside ? 2 : 3);
    shownSeat = seat;
    shownInside = inside;
}
#endif

bool getPortholeLookLimits(const IPlayerControlObject* seat, Vec3& minRotation, Vec3& maxRotation)
{
    IObject* const camera = static_cast<IObject*>(
        seat->getPortholeCamera()->queryInterface(IID_IObject));
    const IObjectTemplate* const cameraTemplate = camera->getTemplate();
    if (!const_cast<IObjectTemplate*>(cameraTemplate)
             ->queryImplementation(CID_RotationalBundleTemplate))
        return false;

    const RotationalBundleTemplate* const rotation =
        static_cast<const RotationalBundleTemplate*>(cameraTemplate);
    minRotation = rotation->m_minRotation;
    maxRotation = rotation->m_maxRotation;

    // [CHOSEN, not recovered] Per-vehicle caps, see kPortholeLimitCaps.
    const IObject* const vehicle = getRootParent(camera);
    if (vehicle && vehicle->getTemplate())
    {
        const std::string name = lowerCase(vehicle->getTemplate()->getName());
        for (unsigned int i = 0; i < sizeof(kPortholeLimitCaps) / sizeof(kPortholeLimitCaps[0]); ++i)
        {
            const PortholeLimitCap& cap = kPortholeLimitCaps[i];
            if (name != cap.vehicle)
                continue;
            if (minRotation.x < -cap.yaw)   minRotation.x = -cap.yaw;
            if (maxRotation.x > cap.yaw)    maxRotation.x = cap.yaw;
            if (minRotation.y < -cap.pitch) minRotation.y = -cap.pitch;
            if (maxRotation.y > cap.pitch)  maxRotation.y = cap.pitch;
        }
    }
    return true;
}

} // namespace world
} // namespace hfe
} // namespace dice
