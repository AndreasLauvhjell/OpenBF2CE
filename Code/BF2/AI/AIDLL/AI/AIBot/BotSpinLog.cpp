// [TEMP] [CHOSEN, not recovered] AIDLL side of openbf2.sv.ai.bot.spinLog. See BotSpinLog.h and
// AI/AIInterface/OpenBF2AiSpinLog.h. [RETIRE-WHEN: bot-spin-cause-found] test tree only.
//
// Lines (all written by the engine writer, see OpenBF2BotSpinLogConsole.cpp):
//   [EV spin]       a bot turned more than 720 degrees within 10 s while moving slower than 1 m/s
//                   (at most one per bot and 10 s). Full snapshot.
//   [EV spinState]  the same snapshot at most once per second while the bot turned more than 180
//                   degrees within the last 10 s.
//   [EV spinSample] the same snapshot every 20 s for every bot (baseline for comparison).

#include "BotSpinLog.h"

#include "BotMain.h"
#include "BotMemory.h"
#include "BotNavigation.h"
#include "SensingAgent.h"
#include "SquadMember.h"
#include "UrgencyMerger.h"
#include "../AIBotActionPlan/BAPStatement.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/InformationManager.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/OpenBF2AiSpinLog.h"
#include "../../../../Core/ClassManager.h"
#include "../../../../Math/Mat4.h"
#include "../../../../Math/Vec3.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <deque>
#include <list>
#include <map>
#include <string>
#include <utility>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {
namespace spinlog {

namespace {

const double kWindow = 10.0;            // seconds of rotation that are summed
const float kEventDegrees = 720.0f;     // [EV spin]: rotation within the window
const float kEventSpeed = 1.0f;         // [EV spin]: horizontal speed below this (m/s)
const float kStateDegrees = 180.0f;     // [EV spinState]: rotation within the window
const double kSampleEvery = 20.0;       // [EV spinSample] period per bot
const double kEventEvery = 10.0;        // minimum time between two [EV spin] of one bot
const double kStateEvery = 1.0;         // minimum time between two [EV spinState] of one bot
const float kPi = 3.14159265f;

const OpenBF2AiSpinLog* block()
{
    static const OpenBF2AiSpinLog* cached = 0;
    static unsigned int misses = 0;
    if (!cached && classManager && (misses++ & 63u) == 0)
        cached = static_cast<const OpenBF2AiSpinLog*>(
            classManager->getSimpleSingleton(std::string(kOpenBF2AiSpinLogName)));
    return cached;
}

struct LookRecord
{
    LookRecord() : time(-1.0), source(0), yawError(0.0f), pitchError(0.0f),
                   finite(true), dirX(0.0f), dirY(0.0f), dirZ(0.0f) {}
    double time;
    int source;
    float yawError, pitchError;
    bool finite;
    float dirX, dirY, dirZ;
};

struct BotState
{
    BotState() : lastTime(-1.0), lastYaw(0.0f), haveYaw(false), absSum(0.0f), netSum(0.0f), chosen(-1),
                 chosenSince(0.0), best(-1), second(-1), bestUrgency(0.0f), secondUrgency(0.0f),
                 nextSample(0.0), lastEvent(-1000.0), lastState(-1000.0) {}
    double lastTime;
    float lastYaw;
    bool haveYaw;
    std::deque<std::pair<double, float> > ring;   // (time, signed yaw step in radians)
    float absSum, netSum;                          // of the ring
    int chosen;                                    // the behaviour the merger holds
    double chosenSince;
    int best, second;                              // at the latest decision
    float bestUrgency, secondUrgency;
    double nextSample, lastEvent, lastState;
    LookRecord look;
};

std::map<unsigned int, BotState>& states()
{
    static std::map<unsigned int, BotState> value;
    return value;
}

double now()
{
    return static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
}

bool finite(float v)
{
    return v == v && v - v == 0.0f;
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

/// Behaviour index names of mods/bf2/AI/AIBehaviours.ai (aiSettings.setBehaviour); other mods may differ.
const char* behaviourName(int index)
{
    static const char* const names[13] = { "Avoid", "MoveTo", "Idle", "Fire", "TakeCover", "Change", "Special",
                                           "Revive", "c4", "Special2", "Special3", "Random", "Triggerable" };
    return index >= 0 && index < 13 ? names[index] : "?";
}

/// "id=<handle> k=<s|o> pos=x,y,z d=<horizontal distance> dy=<target y minus own y>" or "-".
std::string describeTarget(Information* self, unsigned int handle)
{
    if (handle == 0u || handle == 0xFFFFFFFFu || !self)
        return "-";
    Information* const target = informationManager->getInformation(handle);
    if (!target)
    {
        char gone[40];
        std::snprintf(gone, sizeof(gone), "id=%u gone", handle);
        return gone;
    }
    const Vec3& p = target->getPosition();
    const Vec3& s = self->getPosition();
    const float dx = p.x - s.x;
    const float dz = p.z - s.z;
    char text[160];
    std::snprintf(text, sizeof(text), "id=%u k=%c pos=%.1f,%.1f,%.1f d=%.1f dy=%.1f", handle,
                  target->isOfType(ITSoldier) ? 's' : 'o', p.x, p.y, p.z, std::sqrt(dx * dx + dz * dz),
                  p.y - s.y);
    return text;
}

/// Forward of a transformation as a yaw angle (the row at +8, +10 is the unit forward axis).
float yawOf(const Mat4& m)
{
    return std::atan2(m.m[8], m.m[10]);
}

float degrees(float radians)
{
    return radians * 57.2957795f;
}

/// Everything about the bot at this moment: one line body.
std::string snapshot(BotMain* bot, Information* self, BotState& st, double t, float speed, float bodyYaw,
                     float camYaw, bool camFinite)
{
    std::string text;
    SquadMember* const member = bot->getSquadMember();
    put(text, "squad=%d leader=%d", member ? member->getSquadId() : -1,
        member && member->isSquadLeader() ? 1 : 0);

    // body
    const Vec3& pos = self->getPosition();
    put(text, " soldier=%d pose=%d eqType=%d equip=%u pos=%.1f,%.1f,%.1f speed=%.2f",
        self->isOfType(ITSoldier) ? 1 : 0, static_cast<int>(self->getSoldierPose()),
        self->getUnit() ? self->getUnit()->getEquipmentType() : -1, bot->getCurrentEquipment(), pos.x, pos.y, pos.z,
        speed);
    put(text, " bodyYaw=%.0f camYaw=%.0f rot10=%.0f net10=%.0f camFinite=%d", degrees(bodyYaw), degrees(camYaw),
        degrees(st.absSum), degrees(st.netSum), camFinite ? 1 : 0);

    // look control
    const LookRecord& lk = st.look;
    put(text, " lookSrc=%d lookAge=%.2f yawErr=%.0f pitchErr=%.0f dirFinite=%d dir=%.2f,%.2f,%.2f",
        lk.time < 0.0 ? 0 : lk.source, lk.time < 0.0 ? -1.0 : t - lk.time, degrees(lk.yawError),
        degrees(lk.pitchError), lk.finite ? 1 : 0, lk.dirX, lk.dirY, lk.dirZ);

    // movement and input
    SensingAgent* const agent = bot->getSensingAgent();
    const Vec2& move = agent->getMoveDirection();
    put(text, " moveDir=%.2f,%.2f fireAllowed=%d firing=%d", move.x, move.y, bot->isFireAllowed() ? 1 : 0,
        bot->isFiring() ? 1 : 0);

    // sensing agent: which plan owns the look
    BotScript* const sensingPlan = agent->getPlan();
    if (!sensingPlan)
    {
        text += " sensePlan=none";
    }
    else
    {
        const BAPStatement* const statement = static_cast<const BAPStatement*>(sensingPlan);
        put(text, " sensePlan=%d pattern=%d", static_cast<int>(statement->getId()), statement->getPatternId());
    }
    put(text, " senseKind=%s quad=%d planW=%.2f period=%.1f senseTarget=%s",
        agent->spinLogQuadrantPlan() ? "quadrant" : "target", agent->spinLogFocusQuadrant(),
        agent->spinLogPlanWeight(), agent->spinLogCurrentPeriod(),
        describeTarget(self, agent->spinLogPlanTarget()).c_str());
    put(text, " fireTarget=%s", describeTarget(self, bot->getFiringTarget()).c_str());

    // navigation
    BotNavigation* const nav = bot->getBotNavigation();
    const Vec3& goal = nav->getGoal();
    put(text, " navActive=%d navSearch=%d navPending=%d navStuck=%d botStuck=%d island=%u goalDist=%.1f "
              "goal=%.1f,%.1f,%.1f obstacles=%u",
        nav->isActive() ? 1 : 0, nav->isSearchActive() ? 1 : 0, nav->isPathSearchPending() ? 1 : 0,
        nav->getIsStuck() ? 1 : 0, bot->isBotStuck() ? 1 : 0, nav->getLastValidIsland(), nav->getTargetDistance(),
        goal.x, goal.y, goal.z, static_cast<unsigned int>(nav->getObstacles().size()));

    // thinking: the arbitration
    UrgencyGenerator** const generators = bot->getBehaviourUrgencyGenerators();
    const int count = static_cast<int>(BotMain::getNBehaviours());
    const int held = bot->getMemory() ? bot->getMemory()->m_int0 : -1;
    put(text, " behaviour=%d(%s) held=%.1f", held, behaviourName(held),
        st.chosen == held ? t - st.chosenSince : 0.0);
    put(text, " best=%d(%s):%.3f second=%d(%s):%.3f", st.best, behaviourName(st.best), st.bestUrgency, st.second,
        behaviourName(st.second), st.secondUrgency);
    text += " urgencies=";
    bool first = true;
    for (int i = 0; generators && i < count; ++i)
    {
        if (!generators[i])
            continue;
        put(text, "%s%d:%.3f", first ? "" : "|", i, generators[i]->getUrgency(bot));
        first = false;
    }
    if (first)
        text += "-";

    // thinking: the active plan and the orders
    BotScript* const plan = bot->getPlan();
    if (!plan)
    {
        text += " plan=none";
    }
    else
    {
        const BAPStatement* const statement = static_cast<const BAPStatement*>(plan);
        put(text, " plan=%d pattern=%d default=%d", static_cast<int>(statement->getId()),
            statement->getPatternId(), bot->hasDefaultPlan() ? 1 : 0);
    }
    put(text, " takingOrders=%d orders=", bot->isTakingOrders() ? 1 : 0);
    bool anyOrder = false;
    // The order weights (BotMain::getCurrentOrders) are not read: the constructor leaves that pointer unset
    // until the first order arrives, so it can hold any value (a spawned bot crashed here with 0x1).
    for (int i = 0; i < count; ++i)
    {
        std::list<unsigned int>* const targets = bot->getOrderList(static_cast<unsigned char>(i));
        const unsigned int n = targets ? static_cast<unsigned int>(targets->size()) : 0u;
        if (n == 0u)
            continue;
        put(text, "%s%d(%s):n%u", anyOrder ? "|" : "", i, behaviourName(i), n);
        if (n)
            put(text, ":first=%s", describeTarget(self, targets->front()).c_str());
        anyOrder = true;
    }
    if (!anyOrder)
        text += "-";
    return text;
}

} // anonymous namespace

void look(Bot* bot, int source, const Vec3& direction, float yawError, float pitchError)
{
    const OpenBF2AiSpinLog* const log = block();
    if (!log || !log->on(bot->getSide()))
        return;
    LookRecord& record = states()[bot->getBotId()].look;
    record.time = now();
    record.source = source;
    record.yawError = yawError;
    record.pitchError = pitchError;
    record.dirX = direction.x;
    record.dirY = direction.y;
    record.dirZ = direction.z;
    record.finite = finite(direction.x) && finite(direction.y) && finite(direction.z) && finite(yawError) &&
                    finite(pitchError);
}

void decided(BotMain* bot, unsigned int index)
{
    const OpenBF2AiSpinLog* const log = block();
    if (!log || !log->on(bot->getSide()))
        return;
    BotState& st = states()[bot->getBotId()];
    const double t = now();
    if (st.chosen != static_cast<int>(index))
    {
        st.chosen = static_cast<int>(index);
        st.chosenSince = t;
    }
    // The two highest urgencies at this decision.
    st.best = st.second = -1;
    st.bestUrgency = st.secondUrgency = 0.0f;
    UrgencyGenerator** const generators = bot->getBehaviourUrgencyGenerators();
    const int count = static_cast<int>(BotMain::getNBehaviours());
    for (int i = 0; generators && i < count; ++i)
    {
        if (!generators[i])
            continue;
        const float u = generators[i]->getUrgency(bot);
        if (st.best < 0 || u > st.bestUrgency)
        {
            st.second = st.best;
            st.secondUrgency = st.bestUrgency;
            st.best = i;
            st.bestUrgency = u;
        }
        else if (st.second < 0 || u > st.secondUrgency)
        {
            st.second = i;
            st.secondUrgency = u;
        }
    }
}

void update(BotMain* bot)
{
    const OpenBF2AiSpinLog* const log = block();
    if (!log || !log->on(bot->getSide()))
        return;
    if (bot->isDead() || bot->getManDown() || bot->isDeactivated())
        return;
    if (bot->getCurrentEquipment() == 0xFFFFFFFFu)
        return;
    Information* const self = informationManager->getInformation(bot->getCurrentEquipment());
    if (!self)
        return;
    IAIPlayer* const player = bot->getPlayer();
    if (!player)
        return;

    const double t = now();
    BotState& st = states()[bot->getBotId()];
    if (st.lastTime >= 0.0 && t - st.lastTime > 2.0)
    {
        // A gap (death, respawn, equipment change): start the window again.
        st.ring.clear();
        st.absSum = st.netSum = 0.0f;
        st.haveYaw = false;
    }
    st.lastTime = t;

    // Camera yaw: the angle the look control steers (the player's camera).
    const Mat4& camera = *static_cast<const Mat4*>(player->getCameraTransformation());
    const bool camFinite = finite(camera.m[8]) && finite(camera.m[10]);
    const float camYaw = camFinite ? yawOf(camera) : 0.0f;
    const float bodyYaw = yawOf(self->getTransformation());
    if (camFinite)
    {
        if (st.haveYaw)
        {
            float step = camYaw - st.lastYaw;
            while (step > kPi)
                step -= 2.0f * kPi;
            while (step < -kPi)
                step += 2.0f * kPi;
            st.ring.push_back(std::make_pair(t, step));
            st.absSum += std::fabs(step);
            st.netSum += step;
        }
        st.lastYaw = camYaw;
        st.haveYaw = true;
    }
    while (!st.ring.empty() && t - st.ring.front().first > kWindow)
    {
        st.absSum -= std::fabs(st.ring.front().second);
        st.netSum -= st.ring.front().second;
        st.ring.pop_front();
    }
    if (st.absSum < 0.0f)
        st.absSum = 0.0f;

    float speed = 0.0f;
    if (self->getMobile())
    {
        const Vec3& v = self->getMobile()->getSpeed();
        speed = std::sqrt(v.x * v.x + v.z * v.z);
    }

    const bool event = degrees(st.absSum) >= kEventDegrees && speed < kEventSpeed && t - st.lastEvent >= kEventEvery;
    const bool state = !event && degrees(st.absSum) >= kStateDegrees && t - st.lastState >= kStateEvery;
    const bool sample = t >= st.nextSample;
    if (!event && !state && !sample)
        return;

    const std::string line = snapshot(bot, self, st, t, speed, bodyYaw, camYaw, camFinite);
    if (event)
    {
        st.lastEvent = t;
        log->line("spin", bot->getPlayerId(), bot->getSide(), line.c_str());
    }
    else if (state)
    {
        st.lastState = t;
        log->line("spinState", bot->getPlayerId(), bot->getSide(), line.c_str());
    }
    if (sample)
    {
        st.nextSample = t + kSampleEvery;
        if (!event && !state)
            log->line("spinSample", bot->getPlayerId(), bot->getSide(), line.c_str());
    }
}

} // namespace spinlog
} // namespace ai
} // namespace hfe
} // namespace dice
