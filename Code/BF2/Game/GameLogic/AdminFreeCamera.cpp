// [CHOSEN, not recovered] Admin free camera - see AdminFreeCamera.h. Not a recovered retail file;
// the OpenBF2 personal mod adds it. Both images compile it: the server half decides, the client half
// sends the request and keeps the HUD from opening the spawn menu.

#include "AdminFreeCamera.h"
#include "AdminNames.h"

#include <cstdio>
#include <map>
#include <set>

#include "../IGame.h"                                  // game: sendGameEvent, queryInterface
#include "../GameEvents/ToggleFreeCameraEvent.h"
#include "../Objects/IPlayer.h"
#include "../Objects/Base/FreeCamera.h"                // pinTraceView
#include "../../Core/Ids.h"                            // IID_IGameServer
#include "../../IO/Input/PlayerInput.h"
#include "../../IO/Console/Console.h"                  // io::mainConsole
#include "../../Scene/Object/PlayerManager.h"          // world::playerManager

namespace dice {
namespace hfe {
namespace admin_freecam {

namespace {

// Speed multiplier per wheel notch, and its limits (0.1 x = 2 m/s, 10 x = 200 m/s at the retail
// normal speed of 20 m/s).
const float kSpeedStep = 1.25f;
const float kSpeedMin  = 0.1f;
const float kSpeedMax  = 10.0f;

struct SpeedState
{
    SpeedState() : factor(1.0f), wheelHeld(false) {}
    float factor;
    bool  wheelHeld;      // one step per notch: the wheel input may stay set for more than one tick
};

// Spaces and tabs at either end are not part of a name: the server gives a player without a clan tag
// a name with a space in front, and a list typed by hand may carry spaces around the ';'.
std::string trimmed(const std::string& text)
{
    const std::string::size_type first = text.find_first_not_of(" \t");
    if (first == std::string::npos)
        return std::string();
    const std::string::size_type last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

std::string& adminListStorage()
{
    static std::string names;
    return names;
}

// Server: ids of players whose request was accepted. An id counts only while that player's free
// camera flag is still set, so spawning (which clears the flag) ends it without bookkeeping here.
std::set<int>& serverGranted()
{
    static std::set<int> ids;
    return ids;
}

// Client: the local player asked for the camera with openbf2.freecam.
bool& clientRequested()
{
    static bool requested = false;
    return requested;
}

std::map<int, SpeedState>& speeds()
{
    static std::map<int, SpeedState> table;
    return table;
}

bool isServer()
{
    return game && game->queryInterface(IID_IGameServer) != 0;
}

bool inputSet(const io::PlayerInput& input, io::PlayerInputMap index)
{
    return (input.mappingFlags & (1ULL << index)) != 0 && input.inputs[index] != 0.0f;
}

bool serverActive(world::IPlayer* player)
{
    return serverGranted().count(player->getId()) != 0
        && player->getFreeCameraEnabled()
        && !player->getIsAlive()
        && isAdminName(player->getName());
}

void logServer(const char* what, world::IPlayer* player)
{
    std::fprintf(stderr, "[openbf2] admin freecam: %s (player %d '%s')\n", what, player->getId(),
                 player->getName().c_str());
    std::fflush(stderr);
}

} // namespace

const std::string& adminList()
{
    return adminListStorage();
}

void setAdminList(const std::string& names)
{
    adminListStorage() = names;
}

bool isAdminName(const std::string& name)
{
    // [CHOSEN, not recovered] openbf2.sv.admins counts for every admin feature (AdminNames.h).
    if (admin_names::isSharedAdmin(name))
        return true;

    const std::string wanted = trimmed(name);
    if (wanted.empty())
        return false;
    const std::string& list = adminListStorage();
    std::string::size_type start = 0;
    while (start <= list.size())
    {
        std::string::size_type end = list.find(';', start);
        if (end == std::string::npos)
            end = list.size();
        if (trimmed(list.substr(start, end - start)) == wanted)
            return true;
        start = end + 1;
    }
    return false;
}

void handleServerRequest(world::IPlayer* player)
{
    if (!player)
        return;

    if (serverActive(player))
    {
        serverGranted().erase(player->getId());
        player->setFreeCameraEnabled(false);
        logServer("off", player);
        return;
    }

    if (!isAdminName(player->getName()))
    {
        logServer("refused, not in openbf2.sv.adminFreecam", player);
        return;
    }
    if (player->getIsAlive())
    {
        logServer("refused, player is alive", player);
        return;
    }

    serverGranted().insert(player->getId());
    speeds()[player->getId()] = SpeedState();

    // Leave the corpse trace where it is now looking from, as retail's own trace-to-free toggle does.
    if (world::IObject* camera = player->getFreeCamera())
        static_cast<world::FreeCamera*>(camera)->pinTraceView();
    player->setFreeCameraEnabled(true);          // view mode 1; replicated to the client
    logServer("on", player);
}

bool isActive(world::IPlayer* player)
{
    if (!player)
        return false;
    if (isServer())
        return serverActive(player);

    if (!world::playerManager || player != world::playerManager->getLocalHumanPlayer())
        return false;
    if (!clientRequested())
        return false;
    if (player->getIsAlive())
    {
        clientRequested() = false;               // spawned: the camera has ended
        return false;
    }
    return player->getFreeCameraEnabled();
}

float updateSpeed(world::IPlayer* player, const io::PlayerInput& input)
{
    SpeedState& state = speeds()[player->getId()];
    const bool faster = inputSet(input, io::PINextItem);
    const bool slower = inputSet(input, io::PIPrevItem);
    if ((faster || slower) && !state.wheelHeld)
    {
        state.factor = faster ? state.factor * kSpeedStep : state.factor / kSpeedStep;
        if (state.factor < kSpeedMin)
            state.factor = kSpeedMin;
        if (state.factor > kSpeedMax)
            state.factor = kSpeedMax;
    }
    state.wheelHeld = faster || slower;
    return state.factor;
}

void consoleToggle()
{
#if !DEDICATED
    world::IPlayer* const local =
        world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    if (!local || !game || isServer())
    {
        io::mainConsole->output("openbf2.freecam: not connected to a server");
        return;
    }

    if (isActive(local))
    {
        clientRequested() = false;
        game->sendGameEvent(local->getId(), new ToggleFreeCameraEvent());
        io::mainConsole->output("openbf2.freecam: off");
        return;
    }

    if (local->getIsAlive())
    {
        io::mainConsole->output("openbf2.freecam: only while dead");
        return;
    }

    clientRequested() = true;
    speeds()[local->getId()] = SpeedState();
    game->sendGameEvent(local->getId(), new ToggleFreeCameraEvent());
    io::mainConsole->output("openbf2.freecam: requested (the server allows openbf2.sv.adminFreecam names)");
#endif
}

} // namespace admin_freecam
} // namespace hfe
} // namespace dice
