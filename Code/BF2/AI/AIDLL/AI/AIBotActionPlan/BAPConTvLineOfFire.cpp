// [CHOSEN, not recovered] Personal mod: AIDLL side of bot gunners with TV-guided launchers. See
// BAPConTvLineOfFire.h and AI/AIInterface/OpenBF2AiTvMissileSettings.h.

#include "BAPConTvLineOfFire.h"

#include "BAPActionInline.h"
#include "../AIBot/BotMain.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/Information.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../Main/CommonSingletonServer.h"
#include "../../../AIInterface/BFKnowledge/BFObjectEnvironment.h"
#include "../../../AIInterface/BFKnowledge/IAIObject.h"
#include "../../../AIInterface/BFKnowledge/WeaponTemplate.h"            // WGSTVGuided
#include "../../../AIInterface/OpenBF2AiTvMissileSettings.h"
#include "../../../../Core/ClassManager.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

namespace dice {
namespace hfe {

extern ClassManager* classManager;

namespace ai {

namespace tvmissile {

namespace {

typedef OpenBF2AiTvMissileSettings Settings;

Vec3 makeVec3(float x, float y, float z)
{
    Vec3 value;
    value.x = x;
    value.y = y;
    value.z = z;
    return value;
}

} // anonymous namespace

const OpenBF2AiTvMissileSettings* settings()
{
    static const OpenBF2AiTvMissileSettings* cached = 0;
    static unsigned int misses = 0;
    if (!cached && classManager && (misses++ & 63u) == 0)
        cached = static_cast<const OpenBF2AiTvMissileSettings*>(
            classManager->getSimpleSingleton(std::string(kOpenBF2AiTvMissileSettingsName)));
    return cached;
}

bool on(int side)
{
    const Settings* const s = settings();
    return s && s->on(side);
}

bool lineOfFireGate(int side)
{
    const Settings* const s = settings();
    return s && s->on(side) && s->effective(Settings::kLineOfFire, side) != 0.0f;
}

bool clearLine(Bot* bot, WeaponInfo* weapon, Information* self, Information* target)
{
    const Settings* const s = settings();
    if (!s || !bot || !weapon || !self || !target || !CommonSingletonServer::m_iaiObjectEnvironment)
        return true;
    IAIObject* const selfObject = self->getAIObject();
    IAIObject* const targetObject = target->getAIObject();
    if (!selfObject || !targetObject)
        return true;

    const Mat4& origin = weapon->getProjectileOrigin();
    const Vec3 from = makeVec3(origin.m[12], origin.m[13], origin.m[14]);
    const Vec3& targetPosition = target->getPosition();
    const Vec3 to = makeVec3(targetPosition.x,
                             targetPosition.y + s->effective(Settings::kAimUp, bot->getSide()),
                             targetPosition.z);
    Vec3 direction = makeVec3(to.x - from.x, to.y - from.y, to.z - from.z);
    const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y
                                   + direction.z * direction.z);
    if (!(length > 0.001f))
        return true;
    direction.x /= length;
    direction.y /= length;
    direction.z /= length;

    // Start outside the own vehicle and stop at the target's bounding sphere: child parts without an
    // AI object (rotors, pylons, turrets) are not covered by the ignore list.
    IAIObject* const selfPrimary = selfObject->getPrimaryObject();
    IAIObject* const targetPrimary = targetObject->getPrimaryObject();
    const float startOffset = selfPrimary ? selfPrimary->getBoundingRadius() : selfObject->getBoundingRadius();
    const float endOffset = targetPrimary ? targetPrimary->getBoundingRadius() : targetObject->getBoundingRadius();
    if (startOffset + endOffset >= length)
        return true;
    const Vec3 start = makeVec3(from.x + direction.x * startOffset, from.y + direction.y * startOffset,
                                from.z + direction.z * startOffset);
    const Vec3 end = makeVec3(to.x - direction.x * endOffset, to.y - direction.y * endOffset,
                              to.z - direction.z * endOffset);

    std::vector<IAIObject*> ignore;
    ignore.push_back(selfObject);
    ignore.push_back(selfPrimary);
    ignore.push_back(targetObject);
    ignore.push_back(targetPrimary);
    bool beyondSeeThrough = false;
    IAIObjectEnvironment* const environment =
        static_cast<IAIObjectEnvironment*>(CommonSingletonServer::m_iaiObjectEnvironment);
    // Terrain first, then objects; see-through materials block too (the missile collides with them).
    return !environment->collideLineWithWorld(start, end, ignore, false, 0.0f, false, beyondSeeThrough);
}

bool hiddenFromSide(WeaponInfo* weapon, int side)
{
    const Settings* const s = settings();
    return s && weapon && s->codeTemplates > 0 && !s->on(side)
        && weapon->getWeaponGuidanceType() == WGSTVGuided;
}

void logGun(Bot* bot, Information* target, float distance)
{
    // At most one line per bot every 5 s (chooseWeapon runs on every fire-urgency pass).
    static std::vector<double> next;
    if (!bot)
        return;
    const unsigned int id = static_cast<unsigned int>(bot->getBotId());
    if (next.size() <= id)
        next.resize(id + 1, 0.0);
    const double now = bapinline::gameTime();
    if (now < next[id])
        return;
    next[id] = now + 5.0;
    log(bot, "ev=gun t=%.2f team=%d p=%d bot=%s tgt=%s dist=%.1f reason=noLineOfFire",
        now, bot->getSide(), bot->getPlayerId(), bot->getName().c_str(),
        target ? target->getObjectTypeName().c_str() : "-", distance);
}

void setTarget(Bot* bot, Information* target)
{
    const Settings* const s = settings();
    if (!s || !s->setAiTarget || !bot)
        return;
    IAIObject* const object = target ? target->getAIObject() : 0;
    s->setAiTarget(bot->getPlayerId(), object ? object->getObject() : 0);
}

void log(Bot* bot, const char* format, ...)
{
    const Settings* const s = settings();
    if (!s || !s->logLine || !bot)
        return;
    char body[768];
    va_list args;
    va_start(args, format);
    std::vsnprintf(body, sizeof(body), format, args);
    va_end(args);
    s->logLine(bot->getSide(), body);
}

} // namespace tvmissile

BAPConTvLineOfFire::BAPConTvLineOfFire(unsigned int target)
    : m_target(target)
    , m_nextTest(0.0)
    , m_clear(true)
    , m_holds(0)
{
}

BAPConTvLineOfFire::~BAPConTvLineOfFire()
{
}

bool BAPConTvLineOfFire::evaluate(Bot* bot)
{
    const double now = bapinline::gameTime();
    if (now < m_nextTest)
        return m_clear;
    m_nextTest = now + 0.25;

    Information* const self = bapinline::info(bot->getCurrentEquipment());
    Information* const target = bapinline::info(m_target);
    IPIArmament* const armament = self ? self->getArmament() : 0;
    if (!self || !target || !armament || armament->getActiveWeapon() == -1)
    {
        m_clear = true;
        return m_clear;
    }
    WeaponInfo* const weapon =
        WeaponInfoManager::m_instance->getInformation(armament->getWeapon(armament->getActiveWeapon()));
    if (!weapon || weapon->getWeaponGuidanceType() != WGSTVGuided)
    {
        m_clear = true;
        return m_clear;
    }
    const bool clear = tvmissile::clearLine(bot, weapon, self, target);
    if (m_clear && !clear && m_holds < 20)
    {
        ++m_holds;
        const Vec3& position = target->getPosition();
        const Vec3& own = self->getPosition();
        const float dx = position.x - own.x;
        const float dy = position.y - own.y;
        const float dz = position.z - own.z;
        tvmissile::log(bot, "ev=hold t=%.2f team=%d p=%d bot=%s tgt=%s dist=%.1f",
                       now, bot->getSide(), bot->getPlayerId(), bot->getName().c_str(),
                       target->getObjectTypeName().c_str(), std::sqrt(dx * dx + dy * dy + dz * dz));
    }
    m_clear = clear;
    return m_clear;
}

BAPConditionType BAPConTvLineOfFire::getConditionType() const
{
    return BAPCTObjectLineOfFire;
}

} // namespace ai
} // namespace hfe
} // namespace dice
