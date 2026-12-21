// Commander vehicle-drop behavior.

#include "DropVehicle.h"
#include "ObjectMotionArithmetic.h"

#include "CommanderToolsManager.h"
#include "PlayerControlObject.h"
#include "TempVehicleDropLog.h"                  // [TEMP] BF2_LOG_VDROP
#include "../TemplateLeaves.h"
#include "../GameLogicComp/IArmorGLComp.h"
#include "../ObjectLayoutAccess.h"
#include "../../Common/GameEvent.h"
#include "../../IGame.h"
#include "../../IGameLogic.h"
#include "../../../Core/Ids.h"
#include "../../../Core/TempParachuteLog.h"      // [TEMP] BF2_LOG_PARACHUTE
#include "../../../Physics/HeightmapCluster.h"   // [TEMP] terrain clearance
#include "../IObjectTemplate.h"                  // [TEMP] template names
#include "../../../IO/Network/INetworkable.h"
#include "../../../Physics/IPhysicsNode.h"
#include "../../../Scene/Object/ObjectManager.h"
#include "../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"

#if !DEDICATED
#include "../../SingletonServer.h"
#endif

#include <cmath>                                     // [TEMP]
#include <map>                                       // [TEMP]
#include <string>
#include "../../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] shared simulation tick-rate constants

namespace dice {
namespace hfe {
namespace world {

extern IBase* heightmapCluster;                                                 // [TEMP]

namespace {
// [TEMP] [RETIRE-WHEN: parachute-dead-body-verified] Updates logged one by one after the attach.
const int kLoggedDropTicks = 40;
std::map<const void*, int> g_dropTicks;

void logDrop(const char* event, IObject* vehicle, IObject* chute)
{
    const Vec3 p = vehicle->getAbsolutePosition();
    Vec3 speed = Vec3::getZero();
    bool inAir = false;
    IPhysicsNode* const node = static_cast<IPhysicsNode*>(object_detail::LayoutAccess::physicsNode(vehicle));
    if (node)
    {
        speed = node->getPositionalSpeed();
        inAir = node->getIsInAir();
    }
    tempparachute::line(
        "%s role=%s vehicle=%u template=%s pos=%.1f/%.1f/%.1f clearance=%.1f speed=%.2f/%.2f/%.2f "
        "inAir=%d chute=%d chuteFlags=%08x",
        event, gameLogic->isServer() ? "server" : "client",
        vehicle->getNetworkable() ? static_cast<unsigned int>(vehicle->getNetworkable()->m_networkableId) : 0u,
        vehicle->getTemplate()->getName().c_str(), p.x, p.y, p.z,
        p.y - static_cast<IHeightmapCluster*>(heightmapCluster)->getHeightInWorldCoords(p.x, p.z),
        speed.x, speed.y, speed.z, inAir ? 1 : 0, chute ? 1 : 0,
        chute ? static_cast<unsigned int>(chute->getFlags()) : 0u);
}
} // namespace

// . m_vehicle and m_stationaryTime are the two holes in both
// constructors and intentionally retain operator-new residue until their normal writers run.
DropVehicle::DropVehicle(const DropVehicleTemplate* objectTemplate)
    : SimpleObject(objectTemplate)
{
    // [CHOSEN, not recovered] "Vehicle-drop controllers start with defined tracking state".
    // ELF 08176940 / client 5E9EB0 / dedicated 58B310 leave these unwritten.
    // handleUpdate reads the vehicle first and can accumulate time before a movement reset.
    m_vehicle = 0;
    m_stationaryTime = 0.0f;
    m_parachute = 0;
    m_onGroundCount = 0;
    m_vehicleExpired = false;
    m_unusedVehicleCount = 0;
    m_team = 1;
    m_unusedVehicleExpired = false;
    m_landed = false;
    m_previousPosition.x = 0.0f;
    m_previousPosition.y = 0.0f;
    m_previousPosition.z = 0.0f;
    Object::updateFlags(0x800u, 0u);
    m_dropVehicleTemplate = objectTemplate;
#if !DEDICATED
    // BF2.exe 0x005E9F26..0x005E9F33: register the controller, not its vehicle.
    if (SingletonServer::m_iNametagManager)
        SingletonServer::m_iNametagManager->addTouchItem(this);
#endif
}

// BF2.exe 0x005E9F40; dedicated PE 0x0058B690; ELF D0 0x08176B00.
DropVehicle::~DropVehicle()
{
}

// . Returning the stock precedes the ordinary object teardown.
// BF2.exe 0x005E9E70; dedicated PE 0x0058B2E0.
void DropVehicle::destroy(bool force)
{
    if (commanderToolsManager)
        commanderToolsManager->addDropVehicleToTeam(m_team);
#if !DEDICATED
    if (SingletonServer::m_iNametagManager)
        SingletonServer::m_iNametagManager->removeItem(2, this);
#endif
    SimpleObject::destroy(force);
}

// . The repeated object/component reads and the two deliberately
// unchecked pointers (the airborne physics node and landed parachute) are shipped behavior.
void DropVehicle::handleUpdate(float deltaTime, unsigned int)
{
    IObject* const originalVehicle = m_vehicle;
    if (!originalVehicle || !originalVehicle->getArmorComponent())
    {
        objectManager->destroyObject(this);
        m_vehicle = 0;
        return;
    }

    IArmorGLComp* const initialArmor =
        static_cast<IArmorGLComp*>(originalVehicle->getArmorComponent());
#if !DEDICATED
    // BF2.exe 0x005E9FAA..0x005E9FC8: retire the drop marker before following the vehicle.
    if (initialArmor->isDestroyed()
        || static_cast<PlayerControlObject*>(originalVehicle)->vehicleIsUsed())
    {
        if (SingletonServer::m_iNametagManager)
            SingletonServer::m_iNametagManager->removeItem(2, this);
    }
#else
    if (!initialArmor->isDestroyed())
        static_cast<PlayerControlObject*>(originalVehicle)->vehicleIsUsed();
#endif

    setAbsolutePosition(m_vehicle->getAbsolutePosition());
    if (!gameLogic->isServer())
        return;

    if (m_landed)
    {
        if (m_vehicle->getTemplate()->getClassID() == CID_PlayerControlObjectTemplate)
        {
            if (static_cast<PlayerControlObject*>(originalVehicle)->vehicleIsUsed())
                m_unusedVehicleCount = 0;
            else
                ++m_unusedVehicleCount;

            m_unusedVehicleExpired =
                m_unusedVehicleCount > tickrate::ticksPerSecond() * m_dropVehicleTemplate->m_destroyVehicleTime;
            if (m_unusedVehicleExpired)
                objectManager->destroyObject(m_vehicle);
        }
        return;
    }

    IPhysicsNode* const physicsNode = static_cast<IPhysicsNode*>(
        object_detail::LayoutAccess::physicsNode(m_vehicle));
    if (physicsNode->getIsInAir())
        m_onGroundCount = 0;
    else
        ++m_onGroundCount;

    static int onGroundMaxCount = 1;
    // [CHOSEN, not recovered] Retail counts ticks on the ground at 30 Hz: landed after
    // onGroundMaxCount + 1 = 2 ticks (66 ms). Off 30 Hz the same time is converted to ticks, so a
    // touch-down lasts as long before the chute goes. Exactly retail at 30 Hz.
    const int onGroundTicks = tickrate::isRetailRate()
        ? onGroundMaxCount : tickrate::scaledRetailTicks(onGroundMaxCount + 1) - 1;
    m_landed = m_onGroundCount > onGroundTicks;

    IArmorGLComp* const currentArmor =
        static_cast<IArmorGLComp*>(m_vehicle->getArmorComponent());
    if (currentArmor)
        m_landed = currentArmor->isDestroyed() || m_landed;

    const Vec3& currentPosition = getAbsolutePosition();
#if DEDICATED && !defined(_MSC_VER)
    // [CHOSEN, not recovered] Off 30 Hz the distance is scaled by 30 / rate (see the other arm).
    const float stationaryStep = tickrate::retailTickScale();
    // [TEMP] only the vehicle-drop logs below read this; the test above is untouched.
    const float movementSquared =
        (currentPosition.x - m_previousPosition.x) * (currentPosition.x - m_previousPosition.x)
        + (currentPosition.y - m_previousPosition.y) * (currentPosition.y - m_previousPosition.y)
        + (currentPosition.z - m_previousPosition.z) * (currentPosition.z - m_previousPosition.z);
    if (tickrate::isRetailRate()
            ? object_motion_arithmetic::stationary(m_previousPosition,currentPosition)
            : ((currentPosition.x - m_previousPosition.x) * (currentPosition.x - m_previousPosition.x)
               + (currentPosition.y - m_previousPosition.y) * (currentPosition.y - m_previousPosition.y)
               + (currentPosition.z - m_previousPosition.z) * (currentPosition.z - m_previousPosition.z))
                < 0.01f * stationaryStep * stationaryStep)
#else
    const float deltaX = currentPosition.x - m_previousPosition.x;
    const float deltaY = currentPosition.y - m_previousPosition.y;
    const float deltaZ = currentPosition.z - m_previousPosition.z;
    const float movementSquared = deltaX * deltaX + deltaY * deltaY + deltaZ * deltaZ;
    // [CHOSEN, not recovered] Retail compares the movement of one 30 Hz tick with 0.1 m (squared 0.01),
    // that is 3 m/s. Off 30 Hz a tick is shorter, so the distance is scaled by 30 / rate to keep 3 m/s:
    // at 120 Hz the plain 0.1 m per tick meant 12 m/s, and a cargo still speeding up under its chute
    // counted as standing still for 0.5 s and lost the chute high in the air. Exactly retail at 30 Hz.
    const float stationaryStep = tickrate::retailTickScale();
    if (movementSquared < 0.01f * stationaryStep * stationaryStep)
#endif
        m_stationaryTime += deltaTime;
    else
        m_stationaryTime = 0.0f;

    if (m_stationaryTime > 0.5f)
        m_landed = true;

    // [TEMP] [CHOSEN, not recovered] vehicle drop log (BF2_LOG_VDROP): state changes and one line per
    // second of real time. [RETIRE-WHEN: vehicle-drop-tickrate-verified]
    if (tempvdrop::enabled())
    {
        bool& wasStationary = tempvdrop::wasStationary(this);
        const bool stationaryNow = m_stationaryTime > 0.0f;
        const char* event = 0;
        if (m_landed)
            event = "landed";
        else if (stationaryNow && !wasStationary)
            event = "stationaryStart";
        else if (!stationaryNow && wasStationary)
            event = "stationaryReset";
        else if (tempvdrop::secondDue(this))
            event = "air";
        if (event)
            tempvdrop::line(event, this, m_vehicle, std::sqrt(movementSquared), 0.1f * stationaryStep,
                            m_stationaryTime, m_onGroundCount, onGroundTicks, m_parachute != 0);
        wasStationary = stationaryNow;
    }

    const Vec3& sampledPosition = getAbsolutePosition();
    m_previousPosition.x = sampledPosition.x;
    m_previousPosition.y = sampledPosition.y;
    m_previousPosition.z = sampledPosition.z;

    if (tempparachute::enabled())                                               // [TEMP]
    {                                                                           // [TEMP]
        int& ticks = g_dropTicks[this];                                         // [TEMP]
        if (m_landed || ticks < kLoggedDropTicks || tempparachute::due(this))   // [TEMP]
        {                                                                       // [TEMP]
            logDrop(m_landed ? "vdrop-landed" : "vdrop-state", m_vehicle, m_parachute);   // [TEMP]
            tempparachute::line("vdrop-test tick=%d dt=%.4f moved=%.4f stationary=%.3f onGround=%d destroyed=%d", ticks, deltaTime, std::sqrt(movementSquared), m_stationaryTime, m_onGroundCount, currentArmor && currentArmor->isDestroyed() ? 1 : 0);   // [TEMP]
        }                                                                       // [TEMP]
        ++ticks;                                                                // [TEMP]
    }                                                                           // [TEMP]

    if (!m_landed)
        return;

    objectManager->destroyObject(m_parachute);
    m_parachute = 0;
    if (tempvdrop::enabled())                                                   // [TEMP] BF2_LOG_VDROP
        tempvdrop::line("chuteRemoved", this, m_vehicle, 0.0f, 0.1f * stationaryStep, m_stationaryTime,
                        m_onGroundCount, onGroundTicks, false);

    int networkableId = -1;
    io::INetworkable* const networkable = m_vehicle->getNetworkable();
    if (networkable)
    {
        networkableId = networkable->m_networkableId;
        PostRemoteEvent* const event =
            new PostRemoteEvent(ECGameLogic, 23u, false,
                                &networkableId, 4u, 0.0f);
        game->sendGameEventToAll(event);
    }
}

// . The template lookup is intentionally unguarded before createObject;
// shipped content must define "supply_parachute" whenever this controller is used.
void DropVehicle::setVehicle(IObject* vehicle)
{
    m_vehicle = vehicle;
    IObjectTemplate* const parachuteTemplate =
        objectTemplateManager->getTemplate(std::string("supply_parachute"));
    m_parachute = parachuteTemplate->createObject();

    if (m_vehicle && m_parachute)
    {
        m_parachute->init();
        m_vehicle->addChild(m_parachute);
        Vec3 relativePosition = { 0.0f, 2.5f, 0.0f };
        m_parachute->setRelativePosition(relativePosition);
        if (tempvdrop::enabled())                                               // [TEMP] BF2_LOG_VDROP
        {
            tempvdrop::wasStationary(this) = false;
            tempvdrop::line("attach", this, m_vehicle, 0.0f, 0.0f, 0.0f, 0, 0, true);
        }
    }
    g_dropTicks[this] = 0;                                                      // [TEMP]
    if (m_vehicle && tempparachute::enabled())                                  // [TEMP]
        logDrop("vdrop-attach", m_vehicle, m_parachute);                        // [TEMP]
}

} // namespace world
} // namespace hfe
} // namespace dice
