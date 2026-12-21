// [TEMP] [CHOSEN, not recovered] AIDLL side of openbf2.sv.ai.bot.lookLog. See BotLookLog.h and
// AI/AIInterface/OpenBF2AiLookLog.h. [RETIRE-WHEN: bot-look-cause-found] test tree only.
//
// Lines (written by the engine writer, see OpenBF2BotLookLogConsole.cpp):
//   [EV look]       a bot walking on foot whose camera is more than 90 degrees off the walk direction
//                   (at most one per bot and second).
//   [EV lookSample] every bot on foot every 20 s, whatever it does (control).
//   [EV lookSum]    per team every 60 s: walk samples (one per bot and second), how many looked more
//                   than 135 degrees back, and what dominated the sensing decision behind those.

#include "BotLookLog.h"

#include "BotMain.h"
#include "BotMemory.h"
#include "SensingAgent.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/OpenBF2AiLookLog.h"
#include "../../../../Core/ClassManager.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../Math/Mat4.h"
#include "../../../../Math/Vec3.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <map>
#include <string>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {
namespace looklog {

namespace {

const double kStep = 1.0;          // one walk sample per bot and second
const double kControlEvery = 20.0;
const double kSumEvery = 60.0;
const double kRespawnGap = 3.0;    // no update for this long: a new life
const float kLineAngle = 90.0f;
const float kBackAngle = 135.0f;
const float kWalkSpeed = 1.0f;
const int kSources = 9;            // 0..5 the components, 6 random, 7 direction plan, 8 no decision
const char* const kSourceName[kSources] = { "time", "enemy", "friend", "neutral", "ownShots", "enemyShots",
                                            "random", "moveDir", "none" };

const OpenBF2AiLookLog* block()
{
    static const OpenBF2AiLookLog* cached = 0;
    static unsigned int misses = 0;
    if (!cached && classManager && (misses++ & 63u) == 0)
        cached = static_cast<const OpenBF2AiLookLog*>(
            classManager->getSimpleSingleton(std::string(kOpenBF2AiLookLogName)));
    return cached;
}

struct BotState
{
    BotState() : lastSeen(-1.0), nextStep(0.0), nextControl(0.0), haveStart(false), startX(0.0f), startZ(0.0f),
                 decisionTime(-1.0), quadrant(-1), source(8), enemiesSeen(0)
    {
        for (int q = 0; q < 8; ++q)
            for (int c = 0; c < 6; ++c)
                parts[q][c] = 0.0f;
    }
    double lastSeen, nextStep, nextControl;
    bool haveStart;
    float startX, startZ;       // where this life began (first update after a gap)
    double decisionTime;
    int quadrant, source, enemiesSeen;
    float parts[8][6];
};

struct TeamSum
{
    TeamSum() : next(0.0), walk(0), back(0)
    {
        for (int i = 0; i < kSources; ++i)
            by[i] = 0;
    }
    double next;
    unsigned int walk, back, by[kSources];
};

std::map<unsigned int, BotState>& states()
{
    static std::map<unsigned int, BotState> value;
    return value;
}

TeamSum& teamSum(int side)
{
    static TeamSum value[3];
    return value[side == 1 || side == 2 ? side : 0];
}

double now()
{
    return static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
}

void put(std::string& text, const char* format, ...)
{
    char buffer[256];
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    buffer[sizeof(buffer) - 1] = 0;
    text += buffer;
}

/// Unsigned angle in degrees between two XZ vectors, -1 when one of them is about zero.
float angleBetween(float ax, float az, float bx, float bz)
{
    const float length = std::sqrt((ax * ax + az * az) * (bx * bx + bz * bz));
    if (!(length > 0.001f))
        return -1.0f;
    float dot = (ax * bx + az * bz) / length;
    if (dot > 1.0f)
        dot = 1.0f;
    if (dot < -1.0f)
        dot = -1.0f;
    return std::acos(dot) * 57.2957795f;
}

/// The machine's wall clock, to match in-game chat time stamps with the lines.
void putClock(std::string& text)
{
    const std::time_t seconds = std::time(0);
    const std::tm* const local = std::localtime(&seconds);
    if (local)
        put(text, "clock=%02d:%02d:%02d ", local->tm_hour, local->tm_min, local->tm_sec);
}

} // anonymous namespace

void decided(BotMain* bot, const SensingAgent* agent, int quadrant)
{
    const OpenBF2AiLookLog* const log = block();
    if (!log || !log->on(bot->getSide()))
        return;
    BotState& st = states()[bot->getBotId()];
    st.decisionTime = now();
    st.quadrant = quadrant;
    agent->lookLogBreakdown(st.parts, st.enemiesSeen);
    st.source = 6;   // nothing added up: computeTargetQuadrant picked at random
    if (quadrant >= 0 && quadrant < 8)
    {
        float best = 0.0f;
        for (int c = 0; c < 6; ++c)
        {
            if (st.parts[quadrant][c] > best)
            {
                best = st.parts[quadrant][c];
                st.source = c;
            }
        }
    }
}

void decidedDirection(BotMain* bot)
{
    const OpenBF2AiLookLog* const log = block();
    if (!log || !log->on(bot->getSide()))
        return;
    BotState& st = states()[bot->getBotId()];
    st.decisionTime = now();
    st.quadrant = -1;
    st.source = 7;
}

void update(BotMain* bot)
{
    const OpenBF2AiLookLog* const log = block();
    if (!log || !log->on(bot->getSide()))
        return;
    const double t = now();
    const int side = bot->getSide();

    TeamSum& sum = teamSum(side);
    if (sum.next > t + kSumEvery)
        sum = TeamSum();   // the game clock restarted (new round)
    if (t >= sum.next)
    {
        if (sum.walk)
        {
            std::string text;
            putClock(text);
            put(text, "walkSamples=%u back135=%u share=%.1f by=", sum.walk, sum.back,
                100.0 * sum.back / sum.walk);
            for (int i = 0; i < kSources; ++i)
                put(text, "%s%s:%u", i ? "|" : "", kSourceName[i], sum.by[i]);
            log->line("lookSum", -1, side, text.c_str());
        }
        sum = TeamSum();
        sum.next = t + kSumEvery;
    }

    if (bot->isDead() || bot->getManDown() || bot->isDeactivated())
    {
        states().erase(bot->getBotId());
        return;
    }
    BotState& st = states()[bot->getBotId()];
    if (st.lastSeen < 0.0 || t - st.lastSeen > kRespawnGap || t < st.lastSeen)
    {
        st.haveStart = false;
        st.nextStep = t;
    }
    st.lastSeen = t;
    if (t < st.nextStep)
        return;
    st.nextStep = t + kStep;

    if (bot->getCurrentEquipment() == 0xFFFFFFFFu)
        return;
    Information* const self = informationManager->getInformation(bot->getCurrentEquipment());
    IAIPlayer* const player = bot->getPlayer();
    if (!self || !player || !self->isOfType(ITSoldier))
        return;
    SensingAgent* const agent = bot->getSensingAgent();
    if (!agent)
        return;

    const Vec3& position = self->getPosition();
    if (!st.haveStart)
    {
        st.haveStart = true;
        st.startX = position.x;
        st.startZ = position.z;
    }
    const Vec2& move = agent->getMoveDirection();
    float speed = 0.0f;
    if (self->getMobile())
    {
        const Vec3& v = self->getMobile()->getSpeed();
        speed = std::sqrt(v.x * v.x + v.z * v.z);
    }
    const int pose = static_cast<int>(self->getSoldierPose());
    const Mat4& camera = *static_cast<const Mat4*>(player->getCameraTransformation());
    const float camOff = angleBetween(camera.m[8], camera.m[10], move.x, move.y);
    const bool walking = speed >= kWalkSpeed && pose != 4 && camOff >= 0.0f;
    const int source = st.decisionTime < 0.0 ? 8 : st.source;

    if (walking)
    {
        ++sum.walk;
        if (camOff > kBackAngle)
        {
            ++sum.back;
            ++sum.by[source];
        }
    }
    const bool line = walking && camOff > kLineAngle;
    const bool control = t >= st.nextControl;
    if (!line && !control)
        return;
    if (control)
        st.nextControl = t + kControlEvery;

    float quadOff = -1.0f;
    if (st.quadrant >= 0 && st.quadrant < 8)
    {
        Vec2 q;
        q.x = 0.0f;
        q.y = 0.0f;
        agent->getQuadPosition(st.quadrant, q);
        quadOff = angleBetween(q.x, q.y, move.x, move.y);
    }
    const float startDx = st.startX - position.x;
    const float startDz = st.startZ - position.z;

    float sprint = 0.0f;
    const io::PlayerInput* const input = bot->getInput();
    if (input && ((input->mappingFlags >> io::PISprint) & 1ULL))
        sprint = input->inputs[io::PISprint];

    std::string text;
    putClock(text);
    put(text, "pos=%.1f,%.1f,%.1f walk=%.2f,%.2f speed=%.2f sprint=%.0f pose=%d walking=%d camOff=%.0f",
        position.x, position.y, position.z, move.x, move.y, speed, sprint, pose, walking ? 1 : 0, camOff);
    put(text, " quad=%d quadOff=%.0f age=%.1f dom=%s", st.quadrant, quadOff,
        st.decisionTime < 0.0 ? -1.0 : t - st.decisionTime, kSourceName[source]);
    // How far this life has come, and how far the camera is off the direction back to its start.
    put(text, " fromStart=%.0f startOff=%.0f", std::sqrt(startDx * startDx + startDz * startDz),
        angleBetween(camera.m[8], camera.m[10], startDx, startDz));
    put(text, " enemiesSeen=%d firing=%d fireAllowed=%d override=%d", st.enemiesSeen, bot->isFiring() ? 1 : 0,
        bot->isFireAllowed() ? 1 : 0, agent->lookLogOverride() ? 1 : 0);
    // Per quadrant q:time/enemy/friend/neutral/ownShots/enemyShots at the last decision.
    text += " w=";
    for (int q = 0; q < 8; ++q)
        put(text, "%s%d:%.2f/%.2f/%.2f/%.2f/%.2f/%.2f", q ? "|" : "", q, st.parts[q][0], st.parts[q][1],
            st.parts[q][2], st.parts[q][3], st.parts[q][4], st.parts[q][5]);
    put(text, " behaviour=%d takingOrders=%d", bot->getMemory() ? bot->getMemory()->m_int0 : -1,
        bot->isTakingOrders() ? 1 : 0);

    log->line(line ? "look" : "lookSample", bot->getPlayerId(), side, text.c_str());
}

} // namespace looklog
} // namespace ai
} // namespace hfe
} // namespace dice
