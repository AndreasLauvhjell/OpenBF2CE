// [CHOSEN, not recovered] Personal mod: see LadderTestServer.h.

#include "LadderTestServer.h"

#if DEDICATED

#include "../../Core/Ids.h"                      // [TEMP] CID_LadderContainerTemplate
#include "../../Core/OpenBF2LadderLog.h"         // [TEMP]
#include "../../Core/OpenBF2LadderSettings.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../Core/TempLog.h"                  // [TEMP] openbf2.sv.debug.log
#include "../../Math/Mat4.h"
#include "../../Math/Vec3.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../Objects/Game/Ladder.h"
#include "../Objects/ICameraObject.h"            // [TEMP]
#include "../Objects/IObject.h"
#include "../Objects/IObjectTemplate.h"          // [TEMP]
#include "../Objects/IPlayer.h"
#include "../Objects/ISoldier.h"                 // [TEMP]

#include <cmath>
#include <list>
#include <map>
#include <sstream>
#include <string>
#include <utility>

namespace dice {
namespace hfe {
namespace world {

namespace {

// Ladders without a usable horizontal forward axis are left out.
const float kMinimumForwardLength = 0.5f;

// [TEMP] Server time while the test is on, for the log lines, and the interval between samples.
float s_logTime = 0.0f;
const float kLogInterval = 0.5f;

// [TEMP] One line per player that is on a ladder: position and view of the climb.
void logClimbers()
{
    const std::list<IPlayer*>& players = playerManager->getPlayers();
    for (std::list<IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        IPlayer* const player = *it;
        if (!player || !player->getIsAlive())
            continue;
        IObject* const vehicle = player->getVehicle();
        if (!vehicle || !vehicle->getTemplate()
            || vehicle->getTemplate()->getClassID() != CID_LadderContainerTemplate)
            continue;
        ICameraObject* const camera = player->getCamera();
        IObject* const cameraObject =
            camera ? static_cast<IObject*>(camera->queryInterface(IID_IObject)) : 0;
        const Vec3& position = vehicle->getAbsolutePosition();
        ladderlog::write("[srv] t=%.2f climb player=%d name=%s ai=%d pos=(%.2f %.2f %.2f) viewY=%.2f",
                         s_logTime, player->getId(), player->getName().c_str(),
                         player->getIsAIPlayer() ? 1 : 0, position.x, position.y, position.z,
                         cameraObject ? cameraObject->getAbsoluteTransformation().m[9] : 0.0f);
    }
}

std::string ladderRecords()
{
    std::ostringstream records;
    records.setf(std::ios::fixed);
    records.precision(3);
    for (std::map<int, Ladder*>::const_iterator it = ladderMap.begin(); it != ladderMap.end(); ++it)
    {
        Ladder* const ladder = it->second;
        if (!ladder)
            continue;
        const Mat4& transform = ladder->getAbsoluteTransformation();
        const float length = std::sqrt(transform.m[8] * transform.m[8]
                                       + transform.m[10] * transform.m[10]);
        if (length < kMinimumForwardLength)
            continue;
        const Vec3& position = ladder->getAbsolutePosition();
        records << it->first << ' ' << position.x << ' ' << position.y << ' ' << position.z << ' '
                << ladder->getAbsoluteBottom() << ' ' << ladder->getAbsoluteTop() << ' '
                << transform.m[8] / length << ' ' << transform.m[10] / length << ';';
    }
    return records.str();
}

std::string humanRecords()
{
    std::ostringstream records;
    records.setf(std::ios::fixed);
    records.precision(3);
    const std::list<IPlayer*>& players = playerManager->getPlayers();
    for (std::list<IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it)
    {
        IPlayer* const player = *it;
        if (!player || player->getIsAIPlayer() || !player->getIsAlive())
            continue;
        IObject* const vehicle = player->getVehicle();
        if (!vehicle)
            continue;
        const Vec3& position = vehicle->getAbsolutePosition();
        records << position.x << ' ' << position.y << ' ' << position.z << ';';
    }
    return records.str();
}

} // anonymous namespace

void ladderTestServerUpdate(float deltaTime)
{
    const int off = 0;
    if (!settings || !playerManager || settings->intGet(std::string(kLadderTestSetting), off) == 0)
        return;
    s_logTime += deltaTime;                      // [TEMP]

    settings->boolSet(std::string(kLadderLogSetting), templog::enabled());
    settings->stringSet(std::string(kLadderListSetting), ladderRecords());
    settings->stringSet(std::string(kLadderHumansSetting), humanRecords());
    static float nextClimberLog = 0.0f;          // [TEMP]
    if (templog::enabled() && s_logTime >= nextClimberLog)
    {
        nextClimberLog = s_logTime + kLogInterval;
        logClimbers();
    }
}

// [TEMP]
void ladderTestLogMount(int ladderId, ISoldier* soldier, const char* reason, float facing, float pitch,
                        bool fromFront, float belowTop)
{
    const int off = 0;
    if (!soldier || !templog::enabled() || !settings
        || settings->intGet(std::string(kLadderTestSetting), off) == 0)
        return;
    IPlayer* const player = soldier->getOccupingPlayer();
    if (!player)
        return;
    typedef std::pair<float, std::string> Last;
    static std::map<std::pair<int, int>, Last> lines;
    Last& last = lines[std::make_pair(ladderId, player->getId())];
    if (last.second == reason && s_logTime >= last.first && s_logTime - last.first < kLogInterval)
        return;
    last = Last(s_logTime, reason);
    ladderlog::write("[srv] t=%.2f touch ladder=%d player=%d name=%s ai=%d result=\"%s\" facing=%.2f "
                     "pitch=%.1f fromFront=%d belowTop=%.2f",
                     s_logTime, ladderId, player->getId(), player->getName().c_str(),
                     player->getIsAIPlayer() ? 1 : 0, reason, facing, pitch, fromFront ? 1 : 0, belowTop);
}

} // namespace world
} // namespace hfe
} // namespace dice

#endif // DEDICATED
