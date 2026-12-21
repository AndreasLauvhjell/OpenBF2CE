// Path:     [INFERRED] beside DefaultRecoilDeviationComp.h.
// Contents: [CHOSEN, not recovered] visible deviation: the comp, its lookup and its tweak template.

#include "DefaultRecoilDeviationComp.h"

#include <sstream>
#include <string>

#include "../DeviationComponents/SoldierDeviationComp.h"
#include "../../../../Core/SimulationTickRate.h"          // tickrate::ticksPerSecondF
#include "../SwayComponents/DefaultSwayComp.h"
#include "../../IObject.h"
#include "../../IObjectTemplate.h"
#include "../../IPlayer.h"
#include "../../IWeaponObject.h"
#include "../../../Common/OpenBF2Channel.h"                 // serverClientCapabilities
#include "../../../../Core/DeviationVisibleSettings.h"
#include "../../../../Core/Ids.h"
#include "../../../../Core/TempDeviationLog.h"              // [TEMP] BF2_LOG_DEVIATION
#include "../../../../Core/System.h"                    // WorldPref::getTickCount
#include "../../../../IO/Stream/IStream.h"
#include "../../../../Scene/Object/ObjectUtil.h"            // findClosestParentHavingNetworkable
#include "../../../../Scene/Object/PlayerManager.h"

namespace dice {
namespace hfe {
namespace world {

namespace {

// The weapon's SoldierDeviationComp, or null for any other deviation strategy.
SoldierDeviationComp* soldierDeviation(IObject* weapon)
{
    IObjectTemplate* const weaponTemplate =
        weapon ? const_cast<IObjectTemplate*>(weapon->getTemplate()) : 0;
    IObjectTemplateComponent* const authored =
        weaponTemplate ? weaponTemplate->queryComponent(IID_IWeaponDeviationCompTemplate) : 0;
    if (!authored || !authored->queryImplementation(CID_SoldierDeviationCompTemplate))
        return 0;
    IWeaponDeviationComp* const runtime = static_cast<IWeaponDeviationComp*>(
        weapon->queryComponent(IID_IWeaponDeviationComp, IID_IWeaponDeviationComp));
    return static_cast<SoldierDeviationComp*>(runtime);
}

// Without sway values the weapon could show nothing, so it keeps the retail cone.
bool hasSway(IObject* weapon)
{
    IObjectTemplate* const weaponTemplate = const_cast<IObjectTemplate*>(weapon->getTemplate());
    IObjectTemplateComponent* const authored =
        weaponTemplate ? weaponTemplate->queryComponent(IID_IWeaponSwayCompTemplate) : 0;
    const DefaultSwayCompTemplate* const sway = authored
        ? static_cast<const DefaultSwayCompTemplate*>(
              authored->queryImplementation(CID_DefaultSwayCompTemplate))
        : 0;
    return sway && (sway->amplitudeX > 0.0f || sway->amplitudeY > 0.0f);
}

// The player of a human soldier holding the weapon, or null.
IPlayer* humanSoldierPlayer(IObject* weapon)
{
    IObject* const holder = findClosestParentHavingNetworkable(weapon);
    if (!holder || !holder->getTemplate()
        || holder->getTemplate()->getClassID() != CID_SoldierTemplate)
        return 0;
    IWeaponObject* const face =
        static_cast<IWeaponObject*>(weapon->queryInterface(IID_IWeaponObject));
    IPlayer* const player = face ? face->getPlayer() : 0;
    return player && !player->getIsAIPlayer() ? player : 0;
}

// The values that apply to this player, or null. A server uses its own values for a player whose client
// knows the feature; a client uses the server's values for its own soldier.
const deviation_visible::Values* valuesFor(IPlayer& player)
{
    if (openbf2_channel::serverClientCapabilities(player.getId())
        & openbf2_channel::CAP_DEVIATION_VISIBLE)
        return &deviation_visible::serverValue();
    const deviation_visible::ClientValue& client = deviation_visible::clientValue();
    if (client.fromServer && playerManager && &player == playerManager->getLocalHumanPlayer())
        return &client.values;
    return 0;
}

void writeSetting(std::ostringstream& script, const char* name, float value, float defaultValue)
{
    if (value != defaultValue)
        script << "ObjectTemplate.recoilDeviation." << name << ' ' << value << std::endl;
}

} // anonymous namespace

IWeaponRecoilDeviationComp* findVisibleDeviationComp(IObject* weapon)
{
    // The cheap tests first: this runs for every shot and recoil read.
    if (!deviation_visible::serverValue().visible && !deviation_visible::clientValue().values.visible)
        return 0;
    if (!weapon || !weapon->getTemplate())
        return 0;
    IWeaponRecoilDeviationComp* const face = static_cast<IWeaponRecoilDeviationComp*>(
        weapon->queryComponent(IID_IWeaponRecoilDeviationComp, IID_IWeaponRecoilDeviationComp));
    if (!face)
        return 0;
    IPlayer* const player = humanSoldierPlayer(weapon);
    const deviation_visible::Values* const values = player ? valuesFor(*player) : 0;
    if (!values || !values->visible || !(values->ratio > 0.0f) || !hasSway(weapon) || !soldierDeviation(weapon))
        return 0;
    static_cast<DefaultRecoilDeviationComp*>(face)->setActive(
        weapon, values->maxSway, values->holdRemovesAll, values->swayScale, values->kickScale,
        values->ratio, values->kickSmooth);
    return face;
}

DefaultRecoilDeviationComp::DefaultRecoilDeviationComp(
    const DefaultRecoilDeviationCompTemplate* objectTemplate)
    : m_deviationTemplate(objectTemplate)
    , m_weapon(0)
    , m_maxSway(0.0f)
    , m_holdRemovesAll(false)
    , m_swayScale(1.0f)
    , m_kickScale(1.0f)
    , m_ratio(1.0f)
    , m_kickSmooth(0.0f)
    , m_kickRange(0.0f)
    , m_kickTicks{}
    , m_kicks{}
    , m_kickIndex(0)
{
    m_refCount = 1;
    m_object = 0;
    m_initObject = 0;
}

DefaultRecoilDeviationComp::~DefaultRecoilDeviationComp()
{
}

void DefaultRecoilDeviationComp::addRef() { WeaponComp::addRef(); }
int DefaultRecoilDeviationComp::getRef() { return WeaponComp::getRef(); }
int DefaultRecoilDeviationComp::release() { return WeaponComp::release(); }

// The component does not answer IID_IWeaponComp: GenericFireArm drives no part of it.
void* DefaultRecoilDeviationComp::queryInterface(unsigned int iid) const
{
    DefaultRecoilDeviationComp* const self = const_cast<DefaultRecoilDeviationComp*>(this);
    if (iid == IID_IBase || iid == IID_IObjectComponent)
        return static_cast<IObjectComponent*>(self);
    if (iid == IID_IWeaponRecoilDeviationComp)
        return static_cast<IWeaponRecoilDeviationComp*>(self);
    return 0;
}

unsigned int DefaultRecoilDeviationComp::getInterfaceID() const
{
    return IID_IWeaponRecoilDeviationComp;
}

void DefaultRecoilDeviationComp::setActive(IObject* weapon, float maxSway, bool holdRemovesAll,
                                           float swayScale, float kickScale, float ratio,
                                           float kickSmooth)
{
    m_weapon = weapon;
    m_maxSway = maxSway;
    m_holdRemovesAll = holdRemovesAll;
    m_swayScale = swayScale;
    m_kickScale = kickScale;
    m_ratio = ratio;
    m_kickSmooth = kickSmooth;
}

// Degrees for a deviation value: scaled, then the smaller of the two caps that are set.
float DefaultRecoilDeviationComp::amplitudeFor(float deviation) const
{
    const DefaultRecoilDeviationCompTemplate& t = *m_deviationTemplate;
    float amplitude = deviation_visible::clampValue(
        t.swayPerDeviation * deviation * t.scale * m_swayScale * m_ratio, 90.0f);
    if (m_maxSway > 0.0f && amplitude > m_maxSway)
        amplitude = m_maxSway;
    if (t.maxSway > 0.0f && amplitude > t.maxSway)
        amplitude = t.maxSway;
    return amplitude;
}

float DefaultRecoilDeviationComp::getSwayAmplitude() const
{
    const SoldierDeviationComp* const deviation = soldierDeviation(m_weapon);
    return deviation ? amplitudeFor(deviation->getSteadyDeviation()) : 0.0f;
}

float DefaultRecoilDeviationComp::getHoldFloor() const
{
    const SoldierDeviationComp* const deviation = soldierDeviation(m_weapon);
    return deviation && !m_holdRemovesAll ? amplitudeFor(deviation->getBaseDeviation()) : 0.0f;
}

float DefaultRecoilDeviationComp::getSwayRampTime() const
{
    return m_deviationTemplate->swayRampTime;
}

bool DefaultRecoilDeviationComp::getHoldRemovesAll() const { return m_holdRemovesAll; }

float DefaultRecoilDeviationComp::getSpreadShare() const { return 1.0f - m_ratio; }

void DefaultRecoilDeviationComp::noteShot()
{
    const SoldierDeviationComp* const deviation = soldierDeviation(m_weapon);
    const float fire = deviation ? deviation->getFirePartDeviation() : 0.0f;
    m_kickRange = deviation_visible::clampValue(
        m_deviationTemplate->kickPerFireDeviation * fire * m_kickScale * m_ratio, 45.0f);
    tempdeviation::line("shot tick=%d fire=%.4f range=%.4f",            // [TEMP]
                        static_cast<int>(WorldPref::getTickCount()), fire, m_kickRange);
}

void DefaultRecoilDeviationComp::addShotKick(unsigned int tick, float unit)
{
    const float kick = m_kickRange * (2.0f * unit - 1.0f);
    if (m_kickTicks[m_kickIndex] == tick)
    {
        m_kicks[m_kickIndex] += kick;
        return;
    }
    m_kickIndex = (m_kickIndex + 1) % kKickHistory;
    m_kickTicks[m_kickIndex] = tick;
    m_kicks[m_kickIndex] = kick;
}

float DefaultRecoilDeviationComp::getAimKick(unsigned int tick) const
{
    // [CHOSEN, not recovered] A shot of tick s moves the aim in ticks s+1 .. s+n by kick / n each (n from
    // kickSmooth, 1 = all in tick s+1). The sum over the ticks is the kick, so smoothing changes the speed of
    // the movement only. A function of the tick, so a replayed tick gets the same value.
    int window = static_cast<int>(m_kickSmooth * tickrate::ticksPerSecondF() + 0.5f);
    if (window < 1)
        window = 1;
    if (window > kKickHistory - 2)
        window = kKickHistory - 2;
    float sum = 0.0f;
    for (int i = 0; i != kKickHistory; ++i)
    {
        const unsigned int shot = m_kickTicks[i];
        if (shot != 0 && tick > shot && tick - shot <= static_cast<unsigned int>(window))
            sum += m_kicks[i] / static_cast<float>(window);
    }
    return sum;
}

DefaultRecoilDeviationCompTemplate::DefaultRecoilDeviationCompTemplate()
    : swayPerDeviation(0.81f)
    , kickPerFireDeviation(0.99f)
    , swayRampTime(0.15f)
    , scale(1.0f)
    , maxSway(0.0f)
    , m_refCount(1)
{
}

DefaultRecoilDeviationCompTemplate::~DefaultRecoilDeviationCompTemplate()
{
}

void DefaultRecoilDeviationCompTemplate::addRef() { ++m_refCount; }
int DefaultRecoilDeviationCompTemplate::getRef() { return m_refCount; }

int DefaultRecoilDeviationCompTemplate::release()
{
    const int remaining = --m_refCount;
    if (remaining == 0)
        delete this;
    return remaining;
}

void* DefaultRecoilDeviationCompTemplate::queryInterface(unsigned int iid) const
{
    DefaultRecoilDeviationCompTemplate* const self =
        const_cast<DefaultRecoilDeviationCompTemplate*>(this);
    if (iid == IID_IBase || iid == IID_IObjectTemplateComponent || iid == IID_IWeaponCompTemplate)
        return static_cast<IWeaponCompTemplate*>(self);
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    return 0;
}

unsigned int DefaultRecoilDeviationCompTemplate::getClassID() const
{
    return CID_DefaultRecoilDeviationCompTemplate;
}

unsigned int DefaultRecoilDeviationCompTemplate::getInterfaceID()
{
    return IID_IWeaponRecoilDeviationCompTemplate;
}

IObjectComponent* DefaultRecoilDeviationCompTemplate::createComponent()
{
    return new DefaultRecoilDeviationComp(this);
}

void DefaultRecoilDeviationCompTemplate::objectCreated(IObject*) {}
void DefaultRecoilDeviationCompTemplate::objectDestroyed(IObject*) {}
void DefaultRecoilDeviationCompTemplate::setTemplate(IObjectTemplate*) {}

void* DefaultRecoilDeviationCompTemplate::queryImplementation(unsigned int classId)
{
    return classId == CID_DefaultRecoilDeviationCompTemplate ? this : 0;
}

// Writes the authored values back as console script.
bool DefaultRecoilDeviationCompTemplate::makeScript(io::IStream* stream)
{
    std::ostringstream script;
    writeSetting(script, "swayPerDeviation", swayPerDeviation, 0.81f);
    writeSetting(script, "kickPerFireDeviation", kickPerFireDeviation, 0.99f);
    writeSetting(script, "swayRampTime", swayRampTime, 0.15f);
    writeSetting(script, "scale", scale, 1.0f);
    writeSetting(script, "maxSway", maxSway, 0.0f);

    const std::string text = script.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.length())) == text.length();
}

} // namespace world
} // namespace hfe
} // namespace dice
