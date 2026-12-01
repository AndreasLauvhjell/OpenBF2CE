// [CHOSEN, not recovered] Personal mod: see BotLadderTest.h.
//
// One test bot runs these phases for one ladder:
//   walk         retail path search to a point on the navmesh behind the ladder foot
//   mountBottom  face the ladder, look up, walk into it (Ladder::handleCollision mounts)
//   climbUp      look up and push forward until the engine puts the soldier on the top exit
//   hold         crouch on the top exit for openbf2.sv.ai.bot.ladderTestHold seconds
//   mountTop     face the ladder, look down, walk into it
//   climbDown    look down and push forward until the engine puts the soldier at the foot
// A bot that cannot mount steps back and tries again. After a failure it skips that ladder.
//
// [TEMP] openbf2.ladder.log (environment OPENBF2_LADDER_LOG, Core/OpenBF2LadderLog.h) records
// every phase change and a sample of each test bot twice per second.

#include "BotLadderTest.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "CommonSingletonServer.h"
#include "IAIPathfinding.h"
#include "InformationManager.h"
#include "../AIBot/BotMain.h"
#include "../AIBot/BotNavigation.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../AIKnowledge/IPIPhysical.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/Information.h"
#include "../AIPlanInterpreter/MouseControl.h"
#include "../../../AIInterface/BFKnowledge/AIPlayer.h"
#include "../../../AIInterface/BFKnowledge/BFGameEffector.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/IAIObjectPlugIn.h"
#include "../../../../Core/OpenBF2LadderLog.h"
#include "../../../../Core/OpenBF2LadderSettings.h"
#include "../../../../Core/SettingsRepostitory.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../Math/Mat4.h"
#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {
namespace laddertest {

namespace {

// Steering and phase limits of the test.
const float kAlignedYawError = 0.35f;     // rad; walk forward only below this
const float kApproachRadius = 1.2f;       // m, horizontal, to the approach point
const float kApproachHeight = 2.0f;       // m
const float kSprintDistance = 10.0f;      // m
const float kMinimumLadderHeight = 2.0f;  // m
const float kMountUpPitch = 0.35f;        // forward.y of the view when mounting or climbing up
const float kMountDownPitch = -1.2f;      // y of the unnormalised direction when mounting at the top
const float kClimbDownPitch = -0.77f;     // forward.y of the view when climbing down (about 50 degrees)
const double kWalkTimeout = 150.0;        // s
const double kMountTimeout = 4.0;         // s
const double kBackOffTime = 1.0;          // s
const double kClimbTimeout = 60.0;        // s
const int kMaximumAttempts = 3;
const double kSampleInterval = 0.5;       // s

enum Phase { PhaseIdle, PhaseWalk, PhaseMountBottom, PhaseBackOffBottom, PhaseClimbUp,
             PhaseHold, PhaseMountTop, PhaseBackOffTop, PhaseClimbDown };

const char* phaseName(Phase phase)
{
    static const char* const names[] = {"idle", "walk", "mountBottom", "backOffBottom", "climbUp",
                                        "hold", "mountTop", "backOffTop", "climbDown"};
    return names[phase];
}

struct LadderInfo
{
    int id;
    Vec3 position;
    float bottom;
    float top;
    float forwardX;
    float forwardZ;
};

struct BotState
{
    BotState()
        : driving(false), phase(PhaseIdle), ladderId(0), phaseStart(0.0), nextPick(0.0),
          nextSample(0.0), attempts(0), pitchError(0.0f), yawError(0.0f), signCheckTime(0.0),
          signCheckError(0.0f), signCheckInput(0.0f)
    {
        approach.x = approach.y = approach.z = 0.0f;
        lastPosition = approach;
    }

    bool driving;
    Phase phase;
    int ladderId;
    double phaseStart;
    double nextPick;
    double nextSample;
    int attempts;
    float pitchError;
    float yawError;
    double signCheckTime;
    float signCheckError;
    float signCheckInput;
    Vec3 approach;
    Vec3 lastPosition;
    std::set<int> tried;
};

struct Test
{
    Test() : enabled(false), kit(kLadderTestKitDefault), hold(kLadderTestHoldDefault),
             logOn(true), lastTime(0.0), surveyPending(false), lookSign(1.0f), signFlips(0) {}

    bool enabled;
    int kit;
    float hold;
    bool logOn;
    double lastTime;
    bool surveyPending;
    float lookSign;       // sign of the vertical look input on a ladder; +1 is "up" on foot
    int signFlips;
    std::string ladderText;
    std::map<int, LadderInfo> ladders;
    std::map<unsigned int, BotState> bots;
};

Test& test()
{
    static Test instance;
    return instance;
}

#define LADDER_LOG(...)                                   \
    do                                                    \
    {                                                     \
        if (test().logOn)                                 \
            ::dice::hfe::ladderlog::write(__VA_ARGS__);   \
    } while (0)

double gameTime()
{
    return static_cast<const IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
}

Vec3 makeVec3(float x, float y, float z)
{
    Vec3 v;
    v.x = x;
    v.y = y;
    v.z = z;
    return v;
}

float horizontalDistance(const Vec3& a, const Vec3& b)
{
    const float x = a.x - b.x;
    const float z = a.z - b.z;
    return std::sqrt(x * x + z * z);
}

Vec3 unit(const Vec3& v)
{
    const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (length < 0.0001f)
        return makeVec3(0.0f, 0.0f, 1.0f);
    return makeVec3(v.x / length, v.y / length, v.z / length);
}

// The point the engine puts a soldier on when it leaves the ladder at the top.
Vec3 topExit(const LadderInfo& ladder)
{
    return makeVec3(ladder.position.x + ladder.forwardX * kLadderExitOffset, ladder.top + kLadderExitLift,
                    ladder.position.z + ladder.forwardZ * kLadderExitOffset);
}

float readInput(const io::PlayerInput* input, io::PlayerInputMap map)
{
    return input->inputs[map];
}

int idSum(const std::map<int, LadderInfo>& ladders)
{
    int sum = 0;
    for (std::map<int, LadderInfo>::const_iterator it = ladders.begin(); it != ladders.end(); ++it)
        sum += it->first;
    return sum;
}

// Reads the switches and the server's ladder list.
void refresh()
{
    Test& t = test();
    SettingsRepostitory* const repository = ::dice::hfe::settings;
    if (!repository)
    {
        t.enabled = false;
        return;
    }
    const int off = 0;
    t.enabled = repository->intGet(std::string(kLadderTestSetting), off) != 0;
    if (!t.enabled)
        return;
    const bool logDefault = true;
    t.logOn = repository->boolGet(std::string(kLadderLogSetting), logDefault);
    const int kit = repository->intGet(std::string(kLadderTestKitSetting), kLadderTestKitDefault);
    const float hold = repository->floatGet(std::string(kLadderTestHoldSetting), kLadderTestHoldDefault);
    const double now = gameTime();
    if (now + 1.0 < t.lastTime)
        t.bots.clear();   // the game clock restarted: a new level
    t.lastTime = now;
    if (kit != t.kit || hold != t.hold)
        LADDER_LOG("[ai] t=%.2f switches kit=%d hold=%.1f", now, kit, hold);
    t.kit = kit;
    t.hold = hold;

    const std::string empty;
    const std::string& text = repository->stringGet(std::string(kLadderListSetting), empty);
    if (text == t.ladderText)
        return;
    t.ladderText = text;
    const std::size_t previousCount = t.ladders.size();
    const int previousSum = idSum(t.ladders);
    t.ladders.clear();
    std::istringstream records(text);
    std::string record;
    while (std::getline(records, record, ';'))
    {
        std::istringstream fields(record);
        LadderInfo ladder;
        if (fields >> ladder.id >> ladder.position.x >> ladder.position.y >> ladder.position.z
                   >> ladder.bottom >> ladder.top >> ladder.forwardX >> ladder.forwardZ)
            t.ladders[ladder.id] = ladder;
    }
    // Ladders on moving objects change the text often; report only a different set of ladders.
    if (t.ladders.size() == previousCount && idSum(t.ladders) == previousSum)
        return;
    t.surveyPending = !t.ladders.empty();
    LADDER_LOG("[ai] t=%.2f ladder list: %u ladders (switches kit=%d hold=%.1f)", now,
               static_cast<unsigned int>(t.ladders.size()), t.kit, t.hold);
}

// A navmesh point at `position`, tried at two heights above `floor`.
bool navmeshPoint(Information* info, const Vec3& position, float floor, Vec3& out, unsigned int& island)
{
    IPIMobile* const mobile = info->getMobile();
    IPIUnit* const body = info->getUnit();
    if (!mobile || !body || !IAIPathfinding::instance)
        return false;
    static const float heights[] = {0.2f, 1.0f};
    for (unsigned int i = 0; i < 2; ++i)
    {
        const Vec3 probe = makeVec3(position.x, floor + heights[i], position.z);
        unsigned int polygon = 0;
        if (IAIPathfinding::instance->getPolygon(probe, mobile->getVehicleNumber(), polygon, island,
                                                 body->getEquipmentType()))
        {
            out = probe;
            return true;
        }
    }
    return false;
}

// The walk target 1.5 m or 2.5 m behind the ladder foot, on the navmesh.
bool findApproach(Information* info, const LadderInfo& ladder, Vec3& out, unsigned int& island)
{
    static const float distances[] = {1.5f, 2.5f};
    for (unsigned int i = 0; i < 2; ++i)
    {
        const Vec3 behind = makeVec3(ladder.position.x - ladder.forwardX * distances[i], ladder.bottom,
                                     ladder.position.z - ladder.forwardZ * distances[i]);
        if (navmeshPoint(info, behind, ladder.bottom, out, island))
            return true;
    }
    return false;
}

// Once per ladder list: which ladders have navmesh at the foot and on the top exit.
void survey(Information* info)
{
    Test& t = test();
    t.surveyPending = false;
    unsigned int footCount = 0;
    unsigned int topCount = 0;
    for (std::map<int, LadderInfo>::const_iterator it = t.ladders.begin(); it != t.ladders.end(); ++it)
    {
        const LadderInfo& ladder = it->second;
        Vec3 foot = makeVec3(0.0f, 0.0f, 0.0f);
        Vec3 above = foot;
        unsigned int island = 0;
        const bool footOk = findApproach(info, ladder, foot, island);
        const Vec3 exit = topExit(ladder);
        const bool topOk = navmeshPoint(info, exit, ladder.top, above, island);
        footCount += footOk ? 1 : 0;
        topCount += topOk ? 1 : 0;
        LADDER_LOG("[ai] survey ladder=%d pos=(%.1f %.1f %.1f) bottom=%.1f top=%.1f fwd=(%.2f %.2f) "
                   "navFoot=%d navTop=%d",
                   ladder.id, ladder.position.x, ladder.position.y, ladder.position.z, ladder.bottom,
                   ladder.top, ladder.forwardX, ladder.forwardZ, footOk ? 1 : 0, topOk ? 1 : 0);
    }
    LADDER_LOG("[ai] survey done: ladders=%u navFoot=%u navTop=%u",
               static_cast<unsigned int>(t.ladders.size()), footCount, topCount);
}

void enterPhase(Bot* bot, BotState& state, Phase next, const char* reason, const Vec3& position)
{
    LADDER_LOG("[ai] t=%.2f bot=%s id=%u ladder=%d %s -> %s (%s) pos=(%.1f %.1f %.1f) attempt=%d",
               gameTime(), bot->getName().c_str(), bot->getBotId(), state.ladderId,
               phaseName(state.phase), phaseName(next), reason, position.x, position.y, position.z,
               state.attempts);
    state.phase = next;
    state.phaseStart = gameTime();
    state.signCheckTime = 0.0;
}

// Drops the path and its stuck flag, so retail's stuck rule does not act on a bot the test holds.
void stopPath(Bot* bot)
{
    BotNavigation* const navigation = bot->getBotNavigation();
    navigation->reset();
    navigation->clearProgress();
}

// Gives up on the current ladder.
void fail(Bot* bot, BotState& state, const char* reason, const Vec3& position)
{
    enterPhase(bot, state, PhaseIdle, reason, position);
    state.tried.insert(state.ladderId);
    state.ladderId = 0;
    state.attempts = 0;
    state.nextPick = gameTime() + 1.0;
    stopPath(bot);
}

void release(Bot* bot, BotState& state, const char* reason)
{
    LADDER_LOG("[ai] t=%.2f bot=%s id=%u released in %s (%s)", gameTime(), bot->getName().c_str(),
               bot->getBotId(), phaseName(state.phase), reason);
    state = BotState();
    stopPath(bot);
    bot->invalidatePlan();
}

// Releases every input the test or an earlier plan may hold.
void clearInputs(io::PlayerInput* input)
{
    static const io::PlayerInputMap maps[] = {
        io::PIThrottle, io::PIYaw, io::PIPitch, io::PIRoll, io::PISprint, io::PIMouseLookX,
        io::PIMouseLookY, io::PIFire, io::PIAltFire, io::PICrouch, io::PILie, io::PIAction,
        io::PIUse, io::PIReload};
    for (unsigned int i = 0; i < sizeof(maps) / sizeof(maps[0]); ++i)
        input->setInput(maps[i], 0.0f);
}

// Turns a soldier on foot towards `direction` with the retail look helper and walks forward once
// the yaw error is small.
void steer(Bot* bot, Information* info, BotState& state, const Vec3& direction, float throttle, bool sprint)
{
    io::PlayerInput* const input = bot->getInput();
    IPIControlInfo* const control = info->getControlInfo();
    const Mat4* const camera = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation());
    if (!control || !camera)
        return;
    const Vec3 wanted = unit(direction);
    float pitchError = 0.0f;
    float yawError = 0.0f;
    // The helper turns more softly for a soldier with no throttle, so the throttle is set first.
    input->setInput(io::PIThrottle, throttle);
    mouseControlLookAtDirection(bot, wanted, *camera, pitchError, state.pitchError, yawError,
                                state.yawError, 0.0f, control, input, 0.0f, 0.0f, 0.0f);
    state.pitchError = pitchError;
    state.yawError = yawError;
    const bool aligned = std::fabs(yawError) < kAlignedYawError;
    input->setInput(io::PIThrottle, aligned ? throttle : 0.0f);
    input->setInput(io::PISprint, aligned && sprint ? 1.0f : 0.0f);
}

// Holds the ladder camera at the wanted view height (forward.y). The sign of the vertical input on
// a ladder is not proven, so it is reversed when the error grows under a steady input.
void lookOnLadder(Bot* bot, Information* info, BotState& state, float wantedForwardY)
{
    Test& t = test();
    io::PlayerInput* const input = bot->getInput();
    IPIControlInfo* const control = info->getControlInfo();
    const Mat4* const camera = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation());
    if (!control || !camera)
        return;
    const float error = wantedForwardY - camera->m[9];
    float value = std::max(-1.0f, std::min(1.0f, error * 3.0f)) * t.lookSign;
    if (std::fabs(error) < 0.05f)
        value = 0.0f;
    input->setInput(control->getLookVerticalControl(), value);

    const double now = gameTime();
    if (state.signCheckTime == 0.0)
    {
        state.signCheckTime = now;
        state.signCheckError = std::fabs(error);
        state.signCheckInput = value;
    }
    else if (now - state.signCheckTime > 0.5)
    {
        if (std::fabs(state.signCheckInput) > 0.05f && std::fabs(error) > state.signCheckError + 0.1f
            && t.signFlips < 2)
        {
            t.lookSign = -t.lookSign;
            ++t.signFlips;
            LADDER_LOG("[ai] t=%.2f bot=%s vertical look input reversed on the ladder: sign=%.0f "
                       "error %.2f -> %.2f",
                       now, bot->getName().c_str(), t.lookSign, state.signCheckError, std::fabs(error));
        }
        state.signCheckTime = 0.0;
    }
}

bool ladderTaken(int ladderId, unsigned int botId)
{
    const std::map<unsigned int, BotState>& bots = test().bots;
    for (std::map<unsigned int, BotState>::const_iterator it = bots.begin(); it != bots.end(); ++it)
        if (it->first != botId && it->second.driving && it->second.ladderId == ladderId)
            return true;
    return false;
}

// The free ladder with navmesh at its foot that is nearest to a living human, else to the bot.
void pickLadder(Bot* bot, Information* info, BotState& state, const Vec3& position)
{
    Test& t = test();
    const double now = gameTime();
    state.nextPick = now + 5.0;

    std::vector<Vec3> references;
    const std::string empty;
    std::istringstream humans(::dice::hfe::settings->stringGet(std::string(kLadderHumansSetting), empty));
    std::string record;
    while (std::getline(humans, record, ';'))
    {
        std::istringstream fields(record);
        Vec3 human = makeVec3(0.0f, 0.0f, 0.0f);
        if (fields >> human.x >> human.y >> human.z)
            references.push_back(human);
    }
    const bool nearHuman = !references.empty();
    if (!nearHuman)
        references.push_back(position);

    std::vector<std::pair<float, int> > order;
    for (std::map<int, LadderInfo>::const_iterator it = t.ladders.begin(); it != t.ladders.end(); ++it)
    {
        const LadderInfo& ladder = it->second;
        if (ladder.top - ladder.bottom < kMinimumLadderHeight || state.tried.count(ladder.id)
            || ladderTaken(ladder.id, bot->getBotId()))
            continue;
        const Vec3 foot = makeVec3(ladder.position.x, ladder.bottom, ladder.position.z);
        float best = 1.0e9f;
        for (unsigned int i = 0; i < references.size(); ++i)
            best = std::min(best, horizontalDistance(references[i], foot));
        order.push_back(std::make_pair(best, ladder.id));
    }
    std::sort(order.begin(), order.end());

    IPIMobile* const mobile = info->getMobile();
    if (!mobile)
        return;
    const unsigned int botIsland = mobile->getLastValidPosition().island;
    unsigned int withoutNavmesh = 0;
    for (unsigned int i = 0; i < order.size(); ++i)
    {
        const LadderInfo& ladder = t.ladders[order[i].second];
        Vec3 approach = makeVec3(0.0f, 0.0f, 0.0f);
        unsigned int island = 0;
        if (!findApproach(info, ladder, approach, island) || island != botIsland)
        {
            ++withoutNavmesh;
            continue;
        }
        state.ladderId = ladder.id;
        state.approach = approach;
        state.attempts = 0;
        LADDER_LOG("[ai] t=%.2f bot=%s id=%u picks ladder=%d distance=%.1f from=%s height=%.1f "
                   "skippedNoNavmesh=%u",
                   now, bot->getName().c_str(), bot->getBotId(), ladder.id, order[i].first,
                   nearHuman ? "human" : "bot", ladder.top - ladder.bottom, withoutNavmesh);
        enterPhase(bot, state, PhaseWalk, "picked", position);
        return;
    }
    LADDER_LOG("[ai] t=%.2f bot=%s id=%u no ladder: candidates=%u withoutNavmesh=%u tried=%u", now,
               bot->getName().c_str(), bot->getBotId(), static_cast<unsigned int>(order.size()),
               withoutNavmesh, static_cast<unsigned int>(state.tried.size()));
    state.tried.clear();
}

void walk(Bot* bot, Information* info, BotState& state, const Vec3& position)
{
    BotNavigation* const navigation = bot->getBotNavigation();
    const float distance = horizontalDistance(position, state.approach);
    if (distance < kApproachRadius && std::fabs(position.y - state.approach.y) < kApproachHeight)
    {
        stopPath(bot);
        enterPhase(bot, state, PhaseMountBottom, "at the foot", position);
        return;
    }
    if (gameTime() - state.phaseStart > kWalkTimeout)
    {
        fail(bot, state, "walk timeout", position);
        return;
    }
    const Vec3& goal = navigation->getGoal();
    const bool sameGoal = std::fabs(goal.x - state.approach.x) < 0.001f
                          && std::fabs(goal.y - state.approach.y) < 0.001f
                          && std::fabs(goal.z - state.approach.z) < 0.001f;
    if (!sameGoal || !navigation->isSearchActive())
    {
        if (!navigation->initPathfinding(state.approach, 0.0f, 1.0f))
        {
            fail(bot, state, "no path search", position);
            return;
        }
        LADDER_LOG("[ai] t=%.2f bot=%s path search to (%.1f %.1f %.1f)", gameTime(),
                   bot->getName().c_str(), state.approach.x, state.approach.y, state.approach.z);
    }
    Vec2 point;
    point.x = position.x;
    point.y = position.z;
    bool arrived = false;
    bool direct = false;
    const bool havePoint = navigation->updatePath(point, arrived, direct, 0.0f);
    if (navigation->getIsStuck())
    {
        fail(bot, state, "navigation stuck", position);
        return;
    }
    if (arrived && distance < 4.0f)
    {
        stopPath(bot);
        enterPhase(bot, state, PhaseMountBottom, "path end", position);
        return;
    }
    if (havePoint && !direct)
        steer(bot, info, state, makeVec3(point.x - position.x, 0.0f, point.y - position.z), 1.0f,
              distance > kSprintDistance);
}

// Walks into the ladder: from the foot looking up, from the top exit looking down.
void mount(Bot* bot, Information* info, BotState& state, const LadderInfo& ladder, const Vec3& position,
           bool fromTop)
{
    if (gameTime() - state.phaseStart > kMountTimeout)
    {
        if (++state.attempts < kMaximumAttempts)
        {
            enterPhase(bot, state, fromTop ? PhaseBackOffTop : PhaseBackOffBottom, "no mount", position);
            return;
        }
        if (!fromTop)
        {
            fail(bot, state, "no mount at the foot", position);
            return;
        }
        // The bot has no navmesh up here, so the test ends it as retail ends a stuck bot.
        fail(bot, state, "no mount at the top, respawning", position);
        static_cast<IAIGameEffector*>(CommonSingletonServer::m_iaiGameEffector)->respawnBot(bot->getPlayer());
        return;
    }
    const float sign = fromTop ? -1.0f : 1.0f;
    Vec3 direction = makeVec3(ladder.position.x - position.x, 0.0f, ladder.position.z - position.z);
    if (std::sqrt(direction.x * direction.x + direction.z * direction.z) < 0.3f)
        direction = makeVec3(ladder.forwardX * sign, 0.0f, ladder.forwardZ * sign);
    direction = unit(direction);
    direction.y = fromTop ? kMountDownPitch : kMountUpPitch;
    steer(bot, info, state, direction, 1.0f, false);
}

void sample(Bot* bot, Information* info, BotState& state, const Vec3& position, bool onLadder)
{
    const double now = gameTime();
    if (now < state.nextSample)
        return;
    state.nextSample = now + kSampleInterval;
    const Test& t = test();
    const std::map<int, LadderInfo>::const_iterator it = t.ladders.find(state.ladderId);
    const Mat4& body = info->getTransformation();
    const Mat4* const camera = static_cast<const Mat4*>(bot->getPlayer()->getCameraTransformation());
    const io::PlayerInput* const input = bot->getInput();
    BotNavigation* const navigation = bot->getBotNavigation();
    float distance = -1.0f;
    float facing = 0.0f;
    float aboveBottom = 0.0f;
    float belowTop = 0.0f;
    if (it != t.ladders.end())
    {
        const LadderInfo& ladder = it->second;
        distance = horizontalDistance(position, ladder.position);
        facing = body.m[8] * ladder.forwardX + body.m[10] * ladder.forwardZ;
        aboveBottom = position.y - ladder.bottom;
        belowTop = ladder.top - position.y;
    }
    LADDER_LOG("[ai] t=%.2f s bot=%s ladder=%d phase=%s pos=(%.2f %.2f %.2f) dist=%.2f aboveBottom=%.2f "
               "belowTop=%.2f facing=%.2f viewY=%.2f yawErr=%.2f in thr=%.2f lookX=%.2f lookY=%.2f "
               "sprint=%.0f onLadder=%d navActive=%d navStuck=%d hp=%.1f lod=%d",
               now, bot->getName().c_str(), state.ladderId, phaseName(state.phase), position.x, position.y,
               position.z, distance, aboveBottom, belowTop, facing, camera ? camera->m[9] : 0.0f,
               state.yawError, readInput(input, io::PIThrottle), readInput(input, io::PIMouseLookX),
               readInput(input, io::PIMouseLookY), readInput(input, io::PISprint), onLadder ? 1 : 0,
               navigation->isSearchActive() ? 1 : 0, navigation->getIsStuck() ? 1 : 0,
               info->getPhysical() ? info->getPhysical()->getHealth() : -1.0f,
               static_cast<int>(bot->getLodLevel()));
}

// A test bot far from every human can run with its physics off (retail's low detail movement);
// ladders need the collision, so switch it on as AILODManager does for full detail.
void ensurePhysics(Bot* bot, Information* info)
{
    IAIObject* const object = info->getAIObject();
    if (!object || !object->isMobile() || !object->isPhysical())
        return;
    IAIObjectPhysical* const physical = object->getPhysical();
    if (physical && !physical->hasPhysicsEnabled())
    {
        physical->enablePhysics(bot->getSide());
        LADDER_LOG("[ai] t=%.2f bot=%s physics switched on", gameTime(), bot->getName().c_str());
    }
}

} // anonymous namespace

bool drive(Bot* bot)
{
    refresh();
    Test& t = test();
    const std::map<unsigned int, BotState>::iterator found = t.bots.find(bot->getBotId());
    const bool driving = found != t.bots.end() && found->second.driving;
    if (!t.enabled)
    {
        if (driving)
            release(bot, found->second, "test off");
        return false;
    }

    Information* const info = informationManager->getInformation(bot->getCurrentEquipment());
    IAIPlayer* const player = bot->getPlayer();
    const bool kitMatches = t.kit < 0 || (player && bot->getSpawnKit() == t.kit);
    // On a ladder the AI still sees the soldier as the current vehicle.
    const bool onFoot = player && info && info->isOfType(ITSoldier)
                        && player->getCurrentVehicle() == player->getDefaultVehicle();
    if (!kitMatches || !onFoot || bot->getManDown() || t.ladders.empty())
    {
        if (driving)
            release(bot, found->second, !kitMatches ? "other kit" : !onFoot ? "not on foot"
                                        : bot->getManDown() ? "man down" : "no ladders");
        return false;
    }

    BotState& state = t.bots[bot->getBotId()];
    const Vec3 position = info->getPosition();
    const bool onLadder = player->isClimbingLadder();
    if (!state.driving)
    {
        state = BotState();
        state.driving = true;
        stopPath(bot);
        LADDER_LOG("[ai] t=%.2f bot=%s id=%u taken over team=%d kit=%d pos=(%.1f %.1f %.1f)",
                   gameTime(), bot->getName().c_str(), bot->getBotId(), bot->getSide(),
                   bot->getSpawnKit(), position.x, position.y, position.z);
    }
    state.lastPosition = position;
    if (t.surveyPending)
        survey(info);

    ensurePhysics(bot, info);
    io::PlayerInput* const input = bot->getInput();
    clearInputs(input);

    if (state.phase != PhaseIdle && t.ladders.find(state.ladderId) == t.ladders.end())
        fail(bot, state, "ladder gone", position);
    if (state.phase == PhaseIdle)
    {
        if (onLadder)
        {
            // Taken over, or left over, on a ladder: go down first.
            lookOnLadder(bot, info, state, kClimbDownPitch);
            input->setInput(io::PIThrottle, 1.0f);
        }
        else if (gameTime() >= state.nextPick)
            pickLadder(bot, info, state, position);
        sample(bot, info, state, position, onLadder);
        return true;
    }

    const LadderInfo ladder = t.ladders[state.ladderId];
    const double elapsed = gameTime() - state.phaseStart;
    const float middle = (ladder.bottom + ladder.top) * 0.5f;
    if (onLadder && state.phase != PhaseClimbUp && state.phase != PhaseClimbDown)
    {
        // Mounted. The height tells which way to go.
        stopPath(bot);
        const bool fromTop = state.phase == PhaseMountTop || state.phase == PhaseBackOffTop
                             || state.phase == PhaseHold;
        enterPhase(bot, state, fromTop ? PhaseClimbDown : PhaseClimbUp, "mounted", position);
    }

    switch (state.phase)
    {
    case PhaseWalk:
        walk(bot, info, state, position);
        break;
    case PhaseMountBottom:
        mount(bot, info, state, ladder, position, false);
        break;
    case PhaseMountTop:
        mount(bot, info, state, ladder, position, true);
        break;
    case PhaseBackOffBottom:
    case PhaseBackOffTop:
        input->setInput(io::PIThrottle, -1.0f);
        if (elapsed > kBackOffTime)
            enterPhase(bot, state,
                       state.phase == PhaseBackOffTop ? PhaseMountTop : PhaseMountBottom, "retry", position);
        break;
    case PhaseClimbUp:
        bot->getBotNavigation()->clearProgress();
        if (!onLadder)
        {
            if (position.y > middle + 0.5f)
            {
                state.attempts = 0;
                enterPhase(bot, state, PhaseHold, "left the ladder at the top", position);
            }
            else if (++state.attempts < kMaximumAttempts)
            {
                enterPhase(bot, state, PhaseWalk, "left the ladder low", position);
            }
            else
            {
                fail(bot, state, "left the ladder low", position);
            }
        }
        else if (elapsed > kClimbTimeout)
        {
            fail(bot, state, "climb up timeout", position);
        }
        else
        {
            lookOnLadder(bot, info, state, kMountUpPitch);
            input->setInput(io::PIThrottle, 1.0f);
        }
        break;
    case PhaseHold:
        bot->getBotNavigation()->clearProgress();
        if (position.y < ladder.top - 2.0f)
        {
            fail(bot, state, "fell from the top", position);
        }
        else if (elapsed > t.hold)
        {
            enterPhase(bot, state, PhaseMountTop, "hold done", position);
        }
        else
        {
            steer(bot, info, state, makeVec3(ladder.forwardX, 0.0f, ladder.forwardZ), 0.0f, false);
            input->setInput(io::PICrouch, 1.0f);
        }
        break;
    case PhaseClimbDown:
        bot->getBotNavigation()->clearProgress();
        if (!onLadder)
        {
            if (position.y < middle + 0.5f)
            {
                // Done: the next pick takes another ladder.
                enterPhase(bot, state, PhaseIdle, "climbed down", position);
                state.tried.insert(state.ladderId);
                state.ladderId = 0;
                state.nextPick = gameTime() + 2.0;
            }
            else if (++state.attempts < kMaximumAttempts)
            {
                enterPhase(bot, state, PhaseMountTop, "left the ladder high", position);
            }
            else
            {
                fail(bot, state, "left the ladder high", position);
            }
        }
        else if (elapsed > kClimbTimeout)
        {
            fail(bot, state, "climb down timeout", position);
        }
        else
        {
            lookOnLadder(bot, info, state, kClimbDownPitch);
            input->setInput(io::PIThrottle, 1.0f);
        }
        break;
    case PhaseIdle:
        break;
    }
    sample(bot, info, state, position, onLadder);
    return true;
}

bool isDriving(unsigned int botId)
{
    const Test& t = test();
    if (!t.enabled)
        return false;
    const std::map<unsigned int, BotState>::const_iterator found = t.bots.find(botId);
    return found != t.bots.end() && found->second.driving;
}

void noteInactive(Bot* bot)
{
    Test& t = test();
    const std::map<unsigned int, BotState>::iterator found = t.bots.find(bot->getBotId());
    if (found == t.bots.end() || !found->second.driving)
        return;
    const BotState& state = found->second;
    LADDER_LOG("[ai] t=%.2f bot=%s id=%u died or left in %s ladder=%d last=(%.1f %.1f %.1f)", gameTime(),
               bot->getName().c_str(), bot->getBotId(), phaseName(state.phase), state.ladderId,
               state.lastPosition.x, state.lastPosition.y, state.lastPosition.z);
    t.bots.erase(found);
}

void noteStuckRespawn(Bot* bot)
{
    const Test& t = test();
    const std::map<unsigned int, BotState>::const_iterator found = t.bots.find(bot->getBotId());
    if (found == t.bots.end() || !found->second.driving)
        return;
    const BotState& state = found->second;
    LADDER_LOG("[ai] t=%.2f bot=%s id=%u stuck respawn by the retail rule in %s ladder=%d "
               "last=(%.1f %.1f %.1f)",
               gameTime(), bot->getName().c_str(), bot->getBotId(), phaseName(state.phase), state.ladderId,
               state.lastPosition.x, state.lastPosition.y, state.lastPosition.z);
}

#undef LADDER_LOG

} // namespace laddertest
} // namespace ai
} // namespace hfe
} // namespace dice
