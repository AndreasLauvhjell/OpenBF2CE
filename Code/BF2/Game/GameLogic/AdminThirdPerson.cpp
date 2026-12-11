// [CHOSEN, not recovered] Admin third person - see AdminThirdPerson.h. Not a recovered retail file;
// the OpenBF2 personal mod adds it. Both images compile it: the server half decides, the client half
// presses the key.

#include "AdminThirdPerson.h"
#include "AdminNames.h"

#include "../Objects/IPlayer.h"
#include "../Objects/ICameraObject.h"
#include "../../IO/Input/PlayerInput.h"
#if !DEDICATED
#include "../IGame.h"                                  // game
#include "../../IO/Console/Console.h"                  // io::mainConsole
#include "../../Scene/Object/PlayerManager.h"          // world::playerManager
#endif

namespace dice {
namespace hfe {
namespace admin_third_person {

namespace {

std::string& adminListStorage()
{
    static std::string names;
    return names;
}

// The feature's own list or the shared one (AdminNames.h).
bool isListedName(const std::string& name)
{
    return admin_names::listContains(adminListStorage(), name) || admin_names::isSharedAdmin(name);
}

// The same pressed test as the camera keys in ServerGameLogic::checkPlayerTriggers.
bool keyDown(const io::PlayerInput& input, io::PlayerInputMap index)
{
    return (input.mappingFlags & (1ULL << index)) != 0 && input.inputs[index] > 0.5f;
}

#if !DEDICATED
bool& keyQueued()
{
    static bool queued = false;
    return queued;
}
#endif

} // namespace

const std::string& adminList()
{
    return adminListStorage();
}

void setAdminList(const std::string& names)
{
    adminListStorage() = names;
}

bool allowsCameraKeys(world::IPlayer* player, const io::PlayerInput& input)
{
    // Cheap tests first: this runs for every player on foot, every tick.
    if (!player || (adminListStorage().empty() && admin_names::sharedList().empty()))
        return false;
    if (!keyDown(input, io::PIToggleCameraMode) && !keyDown(input, io::PICameraMode1)
        && !keyDown(input, io::PICameraMode2) && !keyDown(input, io::PICameraMode3)
        && !keyDown(input, io::PICameraMode4))
        return false;
    return isListedName(player->getName());
}

void consoleToggle()
{
#if !DEDICATED
    world::IPlayer* const local =
        world::playerManager ? world::playerManager->getLocalHumanPlayer() : 0;
    if (!local || !game)
    {
        io::mainConsole->output("openbf2.thirdperson: not in a game");
        return;
    }
    if (!local->getIsAlive())
    {
        io::mainConsole->output("openbf2.thirdperson: only while alive");
        return;
    }
    keyQueued() = true;
    io::mainConsole->output(
        "openbf2.thirdperson: requested (on foot the server allows openbf2.sv.admins names)");
#endif
}

void applyQueuedKey(world::IPlayer* local, io::PlayerInput& input)
{
#if DEDICATED
    (void)local;
    (void)input;
#else
    if (!keyQueued() || !local)
        return;
    keyQueued() = false;

    world::ICameraObject* const camera = local->getCamera();
    if (!camera)
        return;
    const int mode = static_cast<int>(camera->getViewMode());
    const io::PlayerInputMap key = (mode == 1 || mode == 2) ? io::PICameraMode2 : io::PICameraMode1;
    input.mappingFlags |= 1ULL << key;
    input.inputs[key] = 1.0f;
#endif
}

} // namespace admin_third_person
} // namespace hfe
} // namespace dice
