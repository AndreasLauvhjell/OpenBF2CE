// [TEMP] [CHOSEN, not recovered] Personal mod: console switches openbf2.sv.ai.bot.lookLog (.t1 / .t2) and
// the writer of the [EV look] / [EV lookSample] / [EV lookSum] lines. No retail image has any of this.
// Dedicated server image only. Off by default; also silenced by openbf2.sv.debug.log 0. Lines go to the
// file named by the environment variable BF2_LOG_LOOK ("1" = openbf2.looklog.log), otherwise to stderr.
// [RETIRE-WHEN: bot-look-cause-found] test tree only.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiLookLog.h"
#include "../../Core/ClassManager.h"
#include "../../Core/System.h"                    // WorldPref tick count and tick time
#include "../../Core/TempLog.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../GameLogic/BotLookLog.h"
#include "../IGame.h"
#include "../Objects/IPlayer.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace {

struct State
{
    State() : round(0), startTick(-1) {}
    int round;                       // live rounds since server start; 0 before the first
    int startTick;                   // tick count at the start of that round
};

State& state()
{
    static State s;
    return s;
}

std::FILE* openFile()
{
    const char* const value = std::getenv("BF2_LOG_LOOK");
    if (!value || !*value || std::strcmp(value, "0") == 0)
        return stderr;
    std::FILE* const file = std::fopen(std::strcmp(value, "1") == 0 ? "openbf2.looklog.log" : value, "a");
    return file ? file : stderr;
}

std::FILE* out()
{
    static std::FILE* const file = openFile();
    return file;
}

const std::string& runId()
{
    static std::string id;
    if (id.empty())
    {
        const char* const value = std::getenv("OPENBF2_RUN_ID");
        if (value && *value)
            id = value;
        else
        {
            char text[32] = "run";
            const std::time_t now = std::time(0);
            const std::tm* const local = std::localtime(&now);
            if (local)
                std::strftime(text, sizeof(text), "%Y%m%d-%H%M%S", local);
            id = text;
        }
    }
    return id;
}

/// One log value: spaces and '=' become '_'; an empty text becomes "-".
std::string logValue(const std::string& text)
{
    std::string value = text.empty() ? std::string("-") : text;
    for (std::string::iterator c = value.begin(); c != value.end(); ++c)
        if (*c == ' ' || *c == '=' || *c == '\t' || *c == '\r' || *c == '\n')
            *c = '_';
    return value;
}

std::string playerName(int playerId)
{
    world::IPlayer* const player =
        playerId >= 0 && world::playerManager ? world::playerManager->getPlayerFromId(playerId) : 0;
    return player ? logValue(player->getName()) : std::string("-");
}

void writeLine(const char* tag, int playerId, int team, const char* rest)
{
    if (!templog::enabled())
        return;
    double seconds = 0.0;
    if (state().startTick >= 0)
        seconds = (WorldPref::getTickCount() - state().startTick) * WorldPref::getTickTime();
    const std::string map = game ? game->getCurrentMapName() : std::string();
    std::fprintf(out(), "[EV %s] run=%s rnd=%d t=%.1f p=%d name=%s team=%d map=%s %s\n", tag,
                 runId().c_str(), state().round, seconds, playerId, playerName(playerId).c_str(), team,
                 map.empty() ? "-" : map.c_str(), rest);
    std::fflush(out());
}

OpenBF2AiLookLog makeDefaults()
{
    OpenBF2AiLookLog block;
    block.values[0] = 0.0f;
    block.values[1] = -1.0f;
    block.values[2] = -1.0f;
    block.line = &writeLine;
    return block;
}

OpenBF2AiLookLog& block()
{
    static OpenBF2AiLookLog value = makeDefaults();
    return value;
}

float lookLogGet(int scope)
{
    return block().values[scope];
}

/// Console setter for one switch scope; publishes the block for the AIDLL.
struct LookLogSetter
{
    explicit LookLogSetter(int scope) : m_scope(scope) {}
    void operator()(float value) const
    {
        block().values[m_scope] = value;
        static bool published = false;
        if (!published && classManager)
        {
            classManager->registerSimpleSingleton(std::string(kOpenBF2AiLookLogName), &block());
            published = true;
        }
    }
    int m_scope;
};

} // anonymous namespace

namespace botlooklog {

void roundStarted()
{
    ++state().round;
    state().startTick = WorldPref::getTickCount();
}

} // namespace botlooklog

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// lookLog 1 = [EV look], [EV lookSample] and [EV lookSum] lines for bots; .t1 / .t2 override per team.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.lookLog", float, true, lookLogGet(0), LookLogSetter(0),
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.lookLog.t1", float, true, lookLogGet(1), LookLogSetter(1),
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.lookLog.t2", float, true, lookLogGet(2), LookLogSetter(2),
                              "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
