// [CHOSEN, not recovered] Personal mod: console switches of the bot water rescue (openbf2.sv.ai.waterEscape*)
// and the writer of its [TEMP] log (openbf2.sv.ai.bot.waterLog, env BF2_LOG_WATER; "1" =
// openbf2.waterlog.log, otherwise stderr). No retail image has any of this. Dedicated server image only.
// The log is off by default and also silenced by openbf2.sv.debug.log 0.

#include "../../Core/ConsoleObjectMacro.h"

#if DEDICATED

#include "../../AI/AIInterface/OpenBF2AiWater.h"
#include "../../Core/ClassManager.h"
#include "../../Core/System.h"                    // WorldPref tick count and tick time
#include "../../Core/TempLog.h"
#include "../../Scene/Object/PlayerManager.h"
#include "../GameLogic/WaterEscapeHook.h"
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
    const char* const value = std::getenv("BF2_LOG_WATER");
    if (!value || !*value || std::strcmp(value, "0") == 0)
        return stderr;
    std::FILE* const file = std::fopen(std::strcmp(value, "1") == 0 ? "openbf2.waterlog.log" : value, "a");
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

OpenBF2AiWater makeDefaults()
{
    OpenBF2AiWater block = openBf2AiWaterDefaults();
    block.line = &writeLine;
    return block;
}

OpenBF2AiWater& block()
{
    static OpenBF2AiWater value = makeDefaults();
    return value;
}

void publish()
{
    static bool published = false;
    if (!published && classManager)
    {
        classManager->registerSimpleSingleton(std::string(kOpenBF2AiWaterName), &block());
        published = true;
    }
}

bool getEscape() { return block().escape; }
void setEscape(bool on) { block().escape = on; publish(); }
float getStuckTime() { return block().stuckSeconds; }
void setStuckTime(float s) { block().stuckSeconds = s < 2.0f ? 2.0f : s; publish(); }
float getSearchMin() { return block().searchMin; }
void setSearchMin(float m) { block().searchMin = m < 2.0f ? 2.0f : m; publish(); }
float getSearchMax() { return block().searchMax; }
void setSearchMax(float m) { block().searchMax = m < 5.0f ? 5.0f : m; publish(); }
int getAttempts() { return block().attempts; }
void setAttempts(int n) { block().attempts = n < 1 ? 1 : n; publish(); }
bool getLog() { return block().log; }
void setLog(bool on) { block().log = on; publish(); }

} // anonymous namespace

namespace waterescapehook {

void roundStarted()
{
    publish();
    ++state().round;
    state().startTick = WorldPref::getTickCount();
}

} // namespace waterescapehook

BF2_CONSOLE_OBJECT("openbf2", 1, 0)

BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.waterEscape", bool, true, getEscape(), setEscape, "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.waterEscapeStuckTime", float, true, getStuckTime(), setStuckTime,
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.waterEscapeSearchMin", float, true, getSearchMin(), setSearchMin,
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.waterEscapeSearchMax", float, true, getSearchMax(), setSearchMax,
                              "openbf2.console")
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.waterEscapeAttempts", int, true, getAttempts(), setAttempts,
                              "openbf2.console")
// [TEMP] [RETIRE-WHEN: bot-water-verified]
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.waterLog", bool, true, getLog(), setLog, "openbf2.console")

} // namespace hfe
} // namespace dice

#endif // DEDICATED
