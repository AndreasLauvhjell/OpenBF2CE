// [CHOSEN, not recovered] Personal mod: bots spawn with weapon unlocks. Retail's AI only picks a kit,
// so a bot's chosen unlock level stays 0. The server does not check unlock ownership when it builds
// a kit, so storing a chosen level before the pickup is enough. Settings: openbf2.sv.ai.bot.unlock*.

#include "OpenBF2BotUnlocks.h"

#include "../IGameLogic.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../Objects/Game/Kit.h"
#include "../Objects/Game/KitTemplate.h"
#include "../../Core/OpenBF2BotUnlockSettings.h"

#include <algorithm>
#include <random>

namespace dice {
namespace hfe {

namespace {

int g_pendingKitUnlock = -1;   // game thread only

/// Rolls 0..99. Uses its own generator so the AI's shared random stream is not consumed.
int rollPercent()
{
    static std::mt19937 generator((std::random_device())());
    return std::uniform_int_distribution<int>(0, 99)(generator);
}

/// Tier 2, tier 1 or 0 (default weapon) from the configured chances. When the two chances add up to
/// more than 100, tier 2 keeps its share and tier 1 gets the rest.
int rollTier(const OpenBf2BotUnlockSettings& settings)
{
    const int roll = rollPercent();
    if (roll < settings.unlock2Percent)
        return 2;
    if (roll < settings.unlock2Percent + settings.unlock1Percent)
        return 1;
    return 0;
}

} // anonymous namespace

int openBf2ChooseBotUnlock(world::IPlayer& bot, IGameLogic& logic)
{
    const int team = bot.getTeam();
    const int kit = bot.getKit();
    world::IObjectTemplate* const objectTemplate = logic.getKitTemplate(team, kit);
    if (!objectTemplate)
        return -1;
    world::KitTemplate* const kitTemplate = static_cast<world::KitTemplate*>(objectTemplate);

    const OpenBf2BotUnlockSettings& settings = openBf2BotUnlockSettings();
    const int rolled = settings.enabled ? rollTier(settings) : 0;
    const int highest = kitTemplate->getHighestUnlockLevel();
    const int level = (std::min)(rolled, highest);
    bot.setChosenUnlockLevel(kit, team, level);
    return level;
}

OpenBf2PendingKitUnlock::OpenBf2PendingKitUnlock(int level)
{
    g_pendingKitUnlock = level;
}

OpenBf2PendingKitUnlock::~OpenBf2PendingKitUnlock()
{
    g_pendingKitUnlock = -1;
}

void openBf2ApplyPendingKitUnlock(world::IObject& kit)
{
    if (g_pendingKitUnlock < 0)
        return;
    static_cast<world::Kit&>(kit).setUnlockLevelBeforeSend(g_pendingKitUnlock);
    g_pendingKitUnlock = -1;
}

} // namespace hfe
} // namespace dice
