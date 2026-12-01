// [CHOSEN, not recovered] Personal mod: see LadderTestServer.h.

#include "LadderTestServer.h"

#if DEDICATED

#include "../../Core/OpenBF2LadderSettings.h"
#include "../../Core/SettingsRepostitory.h"
#include "../../Core/TempLog.h"                  // [TEMP] openbf2.sv.debug.log
#include "../../Math/Mat4.h"
#include "../../Math/Vec3.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../Objects/Game/Ladder.h"
#include "../Objects/IObject.h"
#include "../Objects/IPlayer.h"

#include <cmath>
#include <list>
#include <map>
#include <sstream>
#include <string>

namespace dice {
namespace hfe {
namespace world {

namespace {

// Ladders without a usable horizontal forward axis are left out.
const float kMinimumForwardLength = 0.5f;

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

void ladderTestServerUpdate(float)
{
    const int off = 0;
    if (!settings || !playerManager || settings->intGet(std::string(kLadderTestSetting), off) == 0)
        return;

    settings->boolSet(std::string(kLadderLogSetting), templog::enabled());
    settings->stringSet(std::string(kLadderListSetting), ladderRecords());
    settings->stringSet(std::string(kLadderHumansSetting), humanRecords());
}

} // namespace world
} // namespace hfe
} // namespace dice

#endif // DEDICATED
