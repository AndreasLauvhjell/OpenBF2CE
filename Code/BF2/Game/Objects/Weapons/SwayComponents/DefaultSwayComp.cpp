// Path:     [INFERRED] beside DefaultSwayComp.h.
// Contents: [CHOSEN, not recovered] the sway, its hold-breath meter and its tweak template.

#include "DefaultSwayComp.h"

#include <cmath>
#include <istream>
#include <ostream>
#include <sstream>
#include <string>

#include "SwayHoldZoom.h"
// [CHOSEN, not recovered] Optional partner: the bipod branch. Without its header there is no deployed check.
#if __has_include("../BipodComponents/DefaultBipodComp.h")
#include "../BipodComponents/DefaultBipodComp.h"
#define BF2_SWAY_HAS_BIPOD 1
#endif
// [CHOSEN, not recovered] Optional partner: the recoil based deviation branch. Without its header the
// sway runs on its own tweak values only. The deviation never includes the sway.
#if __has_include("../RecoilDeviationComponents/DefaultRecoilDeviationComp.h")
#include "../RecoilDeviationComponents/DefaultRecoilDeviationComp.h"
#define BF2_SWAY_HAS_DEVIATION 1
#endif
#include "../DeviationComponents/DeviationCompTemplate.h"   // SoldierDeviationCompTemplate
#include "../../Game/Soldier.h"
#include "../../IObject.h"
#include "../../IObjectTemplate.h"
#include "../../IPlayer.h"
#include "../../IWeaponObject.h"
#include "../../../Utility/Vars.h"
#include "../../../../Core/Ids.h"
#include "../../../../Core/Random.h"
#include "../../../../Core/StringUtil.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../IO/Stream/IStream.h"
#include "../../../../Scene/Object/ObjectUtil.h"            // findClosestParentHavingNetworkable
#if !DEDICATED
#include "../../../../Scene/Object/PlayerManager.h"
#include "../../../../Sound/BfSound.h"
#endif

namespace dice {
namespace hfe {
namespace world {

namespace {

const float kTwoPi = 6.2831853f;

// The three sounds a mod can define in Common/Sound/OpenBf2_GameSounds.con. A sound the mod does not
// define is not played.
const char* const kSoundBegin  = "openbf2_holdbreath_begin";   // the hold starts
const char* const kSoundDuring = "openbf2_holdbreath_during";  // loops while the hold lasts
const char* const kSoundEnd    = "openbf2_holdbreath_end";     // the hold runs out by itself

// The input tick number, and what a hold-breath loop and a hold-breath zoom last asked for.
unsigned int& tickNumber() { static unsigned int tick = 0; return tick; }
unsigned int& loopRequestTick() { static unsigned int tick = 0; return tick; }
bool& loopPlaying() { static bool playing = false; return playing; }
unsigned int& zoomRequestTick() { static unsigned int tick = 0; return tick; }
float& zoomRequestFactor() { static float factor = 0.0f; return factor; }

void playModSound(const char* name)
{
#if !DEDICATED
    if (g_bfSound)
        g_bfSound->playSound(std::string(name));
#else
    (void)name;
#endif
}

void stopModSound(const char* name)
{
#if !DEDICATED
    if (g_bfSound)
        g_bfSound->stopSound(std::string(name));
#else
    (void)name;
#endif
}

// One draw from the engine random, in (0, 1].
float unitRandom()
{
    return static_cast<float>((static_cast<int>(Rand.getRaw() | 0x80u) >> 7) + 1)
        * 5.9604645e-08f;
}

float clamp01(float value)
{
    return value < 0.0f ? 0.0f : (value > 1.0f ? 1.0f : value);
}

void writeSetting(std::ostringstream& script, const char* name, float value, float defaultValue)
{
    if (value != defaultValue)
        script << "ObjectTemplate.sway." << name << ' ' << value << std::endl;
}

} // anonymous namespace

std::ostream& operator<<(std::ostream& stream, SwayPattern pattern)
{
    switch (pattern)
    {
    case SwayPattern_Vertical:   stream << "vertical";   break;
    case SwayPattern_Horizontal: stream << "horizontal"; break;
    case SwayPattern_Figure8:    stream << "figure8";    break;
    case SwayPattern_Random:     stream << "random";     break;
    case SwayPattern_Random8:    stream << "random8";    break;
    default:                                              break;
    }
    return stream;
}

// An unknown word leaves the pattern as it is.
std::istream& operator>>(std::istream& stream, SwayPattern& pattern)
{
    std::string token;
    stream >> token;
    if (equalsIgnoreCase(token, "vertical"))
        pattern = SwayPattern_Vertical;
    else if (equalsIgnoreCase(token, "horizontal"))
        pattern = SwayPattern_Horizontal;
    else if (equalsIgnoreCase(token, "figure8") || equalsIgnoreCase(token, "figureeight"))
        pattern = SwayPattern_Figure8;
    else if (equalsIgnoreCase(token, "random") || equalsIgnoreCase(token, "randomcircle"))
        pattern = SwayPattern_Random;
    else if (equalsIgnoreCase(token, "random8") || equalsIgnoreCase(token, "randomfigure8"))
        pattern = SwayPattern_Random8;
    return stream;
}

void advanceSwayTick()
{
    ++tickNumber();
}

void endSwayTick()
{
    if (loopPlaying() && loopRequestTick() != tickNumber())
    {
        stopModSound(kSoundDuring);
        loopPlaying() = false;
    }
}

float swayHoldZoomFactor()
{
    return zoomRequestTick() == tickNumber() ? zoomRequestFactor() : 0.0f;
}

float swayHoldZoomBaseFov(IObject* weaponObject, float currentFov)
{
    IWeaponObject* const weapon = weaponObject
        ? static_cast<IWeaponObject*>(weaponObject->queryInterface(IID_IWeaponObject))
        : 0;
    if (!weapon || weapon->getZoom() < 1)
        return 0.0f;
    IWeaponSwayComp* const sway = static_cast<IWeaponSwayComp*>(
        weaponObject->queryComponent(IID_IWeaponSwayComp, IID_IWeaponSwayComp));
    const float hold = sway ? sway->getHoldZoomFactor() : 0.0f;
    const float normal = weapon->getZoomFactor(static_cast<unsigned int>(weapon->getZoom()));
    // Below the weapon's own zoom factor and not past the hold's: the hold zoom is on or on its way.
    return hold > 0.0f && currentFov < normal && currentFov >= hold - 0.001f ? normal : 0.0f;
}

DefaultSwayComp::DefaultSwayComp(const DefaultSwayCompTemplate* objectTemplate)
    : m_swayTemplate(objectTemplate)
    , m_lastTick(0)
    , m_seen(false)
    , m_phase(0.0f)
    , m_fade(0.0f)
    , m_holdScale(1.0f)
    , m_meter(1.0f)
    , m_holding(false)
    , m_keyLatch(false)
    , m_poseScale(1.0f)
    , m_deviationAmp(0.0f)
    , m_bipodScale(1.0f)
    , m_offsetX(0.0f)
    , m_offsetY(0.0f)
    , m_carryX(0.0f)
    , m_carryY(0.0f)
    , m_randomTimer(0.0f)
    , m_lobe(-1)
    , m_roundX(0.0f)
    , m_roundY(0.0f)
    , m_roundPeriod(0.0f)
    , m_angle(0.0f)
{
    m_refCount = 1;
    m_object = 0;
    m_initObject = 0;
    for (int i = 0; i < 2; ++i)
    {
        m_randomTarget[i] = 0.0f;
        m_randomSlow[i] = 0.0f;
        m_randomFast[i] = 0.0f;
    }
}

DefaultSwayComp::~DefaultSwayComp()
{
}

void DefaultSwayComp::addRef() { WeaponComp::addRef(); }
int DefaultSwayComp::getRef() { return WeaponComp::getRef(); }
int DefaultSwayComp::release() { return WeaponComp::release(); }

// The component does not answer IID_IWeaponComp: GenericFireArm drives no part of it.
void* DefaultSwayComp::queryInterface(unsigned int iid) const
{
    DefaultSwayComp* const self = const_cast<DefaultSwayComp*>(this);
    if (iid == IID_IBase || iid == IID_IObjectComponent)
        return static_cast<IObjectComponent*>(self);
    if (iid == IID_IWeaponSwayComp)
        return static_cast<IWeaponSwayComp*>(self);
    return 0;
}

unsigned int DefaultSwayComp::getInterfaceID() const
{
    return IID_IWeaponSwayComp;
}

bool DefaultSwayComp::isHolding() const { return m_holding; }
float DefaultSwayComp::getHoldMeter() const { return m_meter; }
float DefaultSwayComp::getPoseScale() const { return m_poseScale; }
float DefaultSwayComp::getHoldZoomFactor() const { return m_swayTemplate->holdZoomFactor; }

// Back to rest: no hold, no sway built up. Runs when the weapon is not zoomed, was not the active
// one in the previous tick, or has just been picked up.
void DefaultSwayComp::goIdle(IWeaponObject& weapon)
{
    if (m_holding)
        stopHold(weapon, false);
    m_fade = 0.0f;
    m_holdScale = 1.0f;
    m_offsetX = 0.0f;
    m_offsetY = 0.0f;
    m_carryX = 0.0f;
    m_carryY = 0.0f;
    m_randomTimer = 0.0f;
    for (int i = 0; i < 2; ++i)
    {
        m_randomTarget[i] = 0.0f;
        m_randomSlow[i] = 0.0f;
        m_randomFast[i] = 0.0f;
    }
    m_lobe = -1;
}

void DefaultSwayComp::refillMeter(float dt)
{
    const float cooldown = m_swayTemplate->holdCooldown;
    m_meter = cooldown > 0.0f ? m_meter + dt / cooldown : 1.0f;
    if (m_meter > 1.0f)
        m_meter = 1.0f;
}

// The hold-breath meter: holding the sprint key drains it, letting go (or running out) fills it
// again. A hold starts when the key goes down and the meter is above holdMinMeter. A hold that runs
// out needs the key up before the next one.
void DefaultSwayComp::updateHold(const io::PlayerInput& input, float dt, IWeaponObject& weapon)
{
    const DefaultSwayCompTemplate& t = *m_swayTemplate;
    const bool key = ((input.mappingFlags >> io::PISprint) & 1ULL) != 0
        && input.inputs[io::PISprint] != 0.0f;
    if (!key)
        m_keyLatch = false;

    if (t.holdTime <= 0.0f)
    {
        if (m_holding)
            stopHold(weapon, false);
        return;
    }

    if (m_holding)
    {
        m_meter -= dt / t.holdTime;
        if (!key)
        {
            stopHold(weapon, false);
        }
        else if (m_meter <= 0.0f)
        {
            m_meter = 0.0f;
            m_keyLatch = true;
            stopHold(weapon, true);
        }
    }
    else
    {
        refillMeter(dt);
        if (key && !m_keyLatch && m_meter > 0.0f && m_meter >= t.holdMinMeter)
            startHold(weapon);
    }

    if (m_holding)
    {
        // Asked for again in every tick; a tick that does not ask ends the loop and the zoom.
        loopRequestTick() = tickNumber();
        if (!loopPlaying())
        {
            playModSound(kSoundDuring);
            loopPlaying() = true;
        }
        if (t.holdZoomFactor > 0.0f)
        {
            zoomRequestTick() = tickNumber();
            zoomRequestFactor() = t.holdZoomFactor;
        }
    }
}

void DefaultSwayComp::startHold(IWeaponObject& weapon)
{
    m_holding = true;
    playModSound(kSoundBegin);
#if !DEDICATED
    IPlayer* const player = weapon.getPlayer();
    if (m_swayTemplate->holdZoomFactor > 0.0f && player
        && player == playerManager->getLocalHumanPlayer())
        player->setFov(m_swayTemplate->holdZoomFactor, m_swayTemplate->zoomTime());
#else
    (void)weapon;
#endif
}

// timedOut: the meter ran out while the key was still down, the soldier gasps.
void DefaultSwayComp::stopHold(IWeaponObject& weapon, bool timedOut)
{
    m_holding = false;
#if !DEDICATED
    IPlayer* const player = weapon.getPlayer();
    if (m_swayTemplate->holdZoomFactor > 0.0f && player
        && player == playerManager->getLocalHumanPlayer())
    {
        const float normal = weapon.getZoomFactor(static_cast<unsigned int>(weapon.getZoom()));
        if (normal > 0.0f)
            player->setFov(normal, m_swayTemplate->zoomTime());
    }
#else
    (void)weapon;
#endif
    if (timedOut)
        playModSound(kSoundEnd);
}

// The pattern at the current phase, as a point in the unit circle (the ellipse is made from it by
// the two amplitudes).
void DefaultSwayComp::patternUnit(float dt, float& unitX, float& unitY)
{
    const DefaultSwayCompTemplate& t = *m_swayTemplate;
    switch (t.pattern)
    {
    case SwayPattern_Horizontal:
        unitX = std::sin(kTwoPi * m_phase);
        unitY = 0.0f;
        break;
    case SwayPattern_Figure8:
        // Sideways one wave, up and down two: an 8 on its side. The amplitudes decide which way up.
        unitX = std::sin(kTwoPi * m_phase);
        unitY = std::sin(2.0f * kTwoPi * m_phase);
        break;
    case SwayPattern_Random:
    {
        // A new random point in the unit circle every period; the view drifts to it through two
        // smoothing stages. Every stage stays inside the circle, so the sway never leaves it.
        const float period = t.period > 0.1f ? t.period : 0.1f;
        m_randomTimer -= dt;
        if (m_randomTimer <= 0.0f)
        {
            const float radius = std::sqrt(unitRandom());
            const float angle = kTwoPi * unitRandom();
            m_randomTarget[0] = radius * std::cos(angle);
            m_randomTarget[1] = radius * std::sin(angle);
            m_randomTimer = period;
        }
        const float tau = period / 3.0f > 0.05f ? period / 3.0f : 0.05f;
        const float blend = 1.0f - std::exp(-dt / tau);
        for (int i = 0; i < 2; ++i)
        {
            m_randomSlow[i] += (m_randomTarget[i] - m_randomSlow[i]) * blend;
            m_randomFast[i] += (m_randomSlow[i] - m_randomFast[i]) * blend;
        }
        unitX = m_randomFast[0];
        unitY = m_randomFast[1];
        break;
    }
    case SwayPattern_Vertical:
    default:
        unitX = 0.0f;
        unitY = std::sin(kTwoPi * m_phase);
        break;
    }
}

// random8: the sizes and the time of the next round.
void DefaultSwayComp::rollRound()
{
    const DefaultSwayCompTemplate& t = *m_swayTemplate;
    m_roundX = t.amplitudeXMin >= 0.0f
        ? t.amplitudeXMin + (t.amplitudeX - t.amplitudeXMin) * unitRandom() : t.amplitudeX;
    m_roundY = t.amplitudeYMin >= 0.0f
        ? t.amplitudeYMin + (t.amplitudeY - t.amplitudeYMin) * unitRandom() : t.amplitudeY;
    m_roundPeriod = t.period;
    if (t.periodRandom > 0.0f)
        m_roundPeriod *= 1.0f + clamp01(t.periodRandom) * (2.0f * unitRandom() - 1.0f);
    if (t.period > 0.0f && m_roundPeriod < 0.5f)
        m_roundPeriod = 0.5f;
}

void DefaultSwayComp::rollAngle()
{
    const DefaultSwayCompTemplate& t = *m_swayTemplate;
    float degrees = t.angleMin;
    if (t.angleMax > t.angleMin)
        degrees += (t.angleMax - t.angleMin) * unitRandom();
    m_angle = degrees * (kTwoPi / 360.0f);
}

// random8: where the sway wants the view, in degrees. Both halves of the eight start and end in the
// middle, so the sizes, the time and the tilt can change there without the view jumping.
void DefaultSwayComp::random8Offset(float dt, float& degreesX, float& degreesY)
{
    if (m_lobe < 0)
    {
        m_phase = 0.0f;
        rollRound();
        rollAngle();
        m_lobe = 0;
    }
    if (m_roundPeriod > 0.0f)
    {
        m_phase += dt / m_roundPeriod;
        m_phase -= std::floor(m_phase);
    }
    const int lobe = m_phase < 0.5f ? 0 : 1;
    if (lobe != m_lobe)
    {
        if (lobe == 0)
            rollRound();
        if (lobe == 0 || m_swayTemplate->angleEachLobe)
            rollAngle();
        m_lobe = lobe;
    }

    // One wave along the long axis and two across it.
    const float once = std::sin(kTwoPi * m_phase);
    const float twice = std::sin(2.0f * kTwoPi * m_phase);
    const bool standing = m_roundY > m_roundX;
    const float x = m_roundX * (standing ? twice : once);
    const float y = m_roundY * (standing ? once : twice);
    const float c = std::cos(m_angle);
    const float s = std::sin(m_angle);
    degreesX = c * x - s * y;
    degreesY = s * x + c * y;
}

// Sway strength of the soldier's pose. By default it is the weapon's own deviation setting: the pose's
// devMod value (crouch, prone) over the standing one. poseScale...Overwrite replaces it for that
// pose. The zoom modifier and the deviation itself are not used: zoomed deviation is near zero.
float DefaultSwayComp::computePoseScale(IObject* weaponObject) const
{
    IObject* const soldierObject = findClosestParentHavingNetworkable(weaponObject);
    if (!soldierObject || !soldierObject->getTemplate()
        || soldierObject->getTemplate()->getClassID() != CID_SoldierTemplate)
        return 1.0f;

    const DefaultSwayCompTemplate& t = *m_swayTemplate;
    const SoldierPose pose = static_cast<Soldier*>(soldierObject)->getPose();
    if (pose != SoldierPose_Crouch && pose != SoldierPose_Prone)
        return 1.0f;
    const float overwrite = pose == SoldierPose_Crouch ? t.poseScaleCrouchOverwrite
                                                       : t.poseScaleProneOverwrite;
    if (overwrite >= 0.0f)
        return overwrite;

    IObjectTemplate* const weaponTemplate = const_cast<IObjectTemplate*>(weaponObject->getTemplate());
    IObjectTemplateComponent* const deviation =
        weaponTemplate ? weaponTemplate->queryComponent(IID_IWeaponDeviationCompTemplate) : 0;
    const SoldierDeviationCompTemplate* const poses = deviation
        ? static_cast<const SoldierDeviationCompTemplate*>(
              deviation->queryImplementation(CID_SoldierDeviationCompTemplate))
        : 0;
    if (!poses || !(poses->getDevModStand() > 0.0f))
        return 1.0f;
    return (pose == SoldierPose_Crouch ? poses->getDevModCrouch() : poses->getDevModLie())
        / poses->getDevModStand();
}

// Adds `units` of mouse look to a mapped look axis, in whole hundredths (what a PlayerAction keeps);
// the rest is carried to the next tick. The sway is added to the player's own movement; with
// swayMouseOverrides() a mouse movement larger than the sway drops it (BF2142).
void DefaultSwayComp::deliver(io::PlayerInput& input, int look, float units, float& carry) const
{
    const float total = units + carry;
    float scaled = total * 100.0f;
    if (scaled > 32767.0f)
        scaled = 32767.0f;
    else if (!(scaled >= -32767.0f))
        scaled = -32767.0f;
    const int hundredths = static_cast<int>(scaled);
    carry = total - static_cast<float>(hundredths) / 100.0f;
    if (hundredths == 0 || !((input.mappingFlags >> look) & 1ULL))
        return;

    const float own = input.inputs[look];
    if (swayMouseOverrides() && !(std::fabs(units) > std::fabs(own)))
        return;

    // Added in whole hundredths, within what one axis of a PlayerAction holds.
    float ownScaled = own * 100.0f;
    if (ownScaled > 32767.0f)
        ownScaled = 32767.0f;
    else if (!(ownScaled >= -32767.0f))
        ownScaled = -32767.0f;
    int sum = static_cast<int>(ownScaled) + hundredths;
    sum = sum > 32767 ? 32767 : (sum < -32767 ? -32767 : sum);
    // A quarter hundredth of headroom keeps float rounding from truncating the value to one less.
    const float headroom = sum > 0 ? 0.25f : (sum < 0 ? -0.25f : 0.0f);
    input.inputs[look] = (static_cast<float>(sum) + headroom) / 100.0f;
}

namespace {
float g_swayScale = 1.0f;    // openbf2.sway.scale
bool  g_suppressionSway = true;          // openbf2.sway.suppression
float g_suppressionSwayScale = 1.0f;     // openbf2.sway.suppressionScale
bool  g_swayMouseOverrides = false;      // openbf2.sway.mouseOverrides
} // namespace

bool suppressionSway() { return g_suppressionSway; }
void setSuppressionSway(bool enabled) { g_suppressionSway = enabled; }
float suppressionSwayScale() { return g_suppressionSwayScale; }

void setSuppressionSwayScale(float scale)
{
    // NaN and negative values become 0.
    g_suppressionSwayScale = scale > 10.0f ? 10.0f : (scale > 0.0f ? scale : 0.0f);
}

namespace {
SwaySuppressionSource g_suppressionSource = 0;
}

void setSwaySuppressionSource(SwaySuppressionSource source) { g_suppressionSource = source; }

float suppressionSwayFactor()
{
    if (g_suppressionSway && g_suppressionSource)
    {
        float level = g_suppressionSource();
        level = level > 1.0f ? 1.0f : (level > 0.0f ? level : 0.0f);
        return 1.0f + level * g_suppressionSwayScale;
    }
    return 1.0f;
}

bool swayMouseOverrides() { return g_swayMouseOverrides; }
void setSwayMouseOverrides(bool enabled) { g_swayMouseOverrides = enabled; }

float swayScale() { return g_swayScale; }
void setSwayScale(float scale)
{
    g_swayScale = !(scale > 0.0f) ? 0.0f : scale > 10.0f ? 10.0f : scale;
}

void DefaultSwayComp::updateSway(io::PlayerInput& input, float dt)
{
    IObject* const object = getObject();
    IWeaponObject* const weapon = object
        ? static_cast<IWeaponObject*>(object->queryInterface(IID_IWeaponObject))
        : 0;
    if (!weapon || !(dt > 0.0f))
        return;

    const DefaultSwayCompTemplate& t = *m_swayTemplate;
    const unsigned int tick = tickNumber();
    if (!m_seen || m_lastTick + 1 != tick)
        goIdle(*weapon);
    m_seen = true;
    m_lastTick = tick;

    if (t.onlyWhenZoomed && weapon->getZoom() < 1)
    {
        goIdle(*weapon);
        refillMeter(dt);
        return;
    }

    updateHold(input, dt, *weapon);

    // How much of the sway is left: built up after zooming in, calmed by a hold, set by the pose.
    m_fade = t.fadeIn > 0.0f ? m_fade + dt / t.fadeIn : 1.0f;
    if (m_fade > 1.0f)
        m_fade = 1.0f;
    const float holdTarget = m_holding ? clamp01(t.holdStrength) : 1.0f;
    if (t.holdFadeTime > 0.0f)
    {
        const float step = dt / t.holdFadeTime;
        if (m_holdScale < holdTarget)
            m_holdScale = m_holdScale + step > holdTarget ? holdTarget : m_holdScale + step;
        else
            m_holdScale = m_holdScale - step < holdTarget ? holdTarget : m_holdScale - step;
    }
    else
    {
        m_holdScale = holdTarget;
    }
    m_poseScale = computePoseScale(object);

    // [CHOSEN, not recovered] Visible deviation, when present and on for this weapon, gives the size
    // of the sway (degrees, larger axis). Null = the sway's own tweak values, exactly as without it.
#ifdef BF2_SWAY_HAS_DEVIATION
    IWeaponRecoilDeviationComp* const deviation = findVisibleDeviationComp(object);
#else
    void* const deviation = 0;
#endif
    float deviationFloor = 0.0f;
    bool deviationHoldRemovesAll = false;
#ifdef BF2_SWAY_HAS_DEVIATION
    if (deviation)
    {
        const float wanted = deviation->getSwayAmplitude();
        const float ramp = deviation->getSwayRampTime();
        if (wanted > m_deviationAmp && ramp > 0.0f)
        {
            const float k = dt / ramp;
            m_deviationAmp += (wanted - m_deviationAmp) * (k > 1.0f ? 1.0f : k);
        }
        else
        {
            m_deviationAmp = wanted;
        }
        deviationFloor = deviation->getHoldFloor();
        deviationHoldRemovesAll = deviation->getHoldRemovesAll();
    }
    else
    {
        m_deviationAmp = 0.0f;
    }
#endif

    // [CHOSEN, not recovered] A weapon deployed on its bipod sways less; the change eases in and out
    // over half a second so the view does not jump.
#ifdef BF2_SWAY_HAS_BIPOD
    const float bipodTarget = findDeployedBipodComp(object) ? t.deployedBipodScale : 1.0f;
#else
    const float bipodTarget = 1.0f;
#endif
    const float bipodStep = dt / 0.5f;
    if (m_bipodScale < bipodTarget)
        m_bipodScale = m_bipodScale + bipodStep > bipodTarget ? bipodTarget : m_bipodScale + bipodStep;
    else
        m_bipodScale = m_bipodScale - bipodStep < bipodTarget ? bipodTarget : m_bipodScale - bipodStep;

    float wantedX = 0.0f;
    float wantedY = 0.0f;
    if (t.pattern == SwayPattern_Random8)
    {
        random8Offset(dt, wantedX, wantedY);
    }
    else
    {
        if (t.period > 0.0f)
        {
            m_phase += dt / t.period;
            m_phase -= std::floor(m_phase);
        }
        float unitX = 0.0f;
        float unitY = 0.0f;
        patternUnit(dt, unitX, unitY);
        wantedX = t.amplitudeX * unitX;
        wantedY = t.amplitudeY * unitY;
    }

    // Where the sway wants the view, in degrees; this tick moves it by the difference.
    // The sway owns this product: everything that changes the sway size is one factor here.
    float scale = m_fade * m_holdScale * m_poseScale * m_bipodScale * swayScale()
                * suppressionSwayFactor();
    if (deviation)
    {
        // With visible deviation the pose, the bipod and openbf2.sway.scale are already inside the
        // deviation size, so they count once: only fade, hold and suppression stay here. The
        // pattern is scaled so its larger tweak axis becomes the deviation size.
        const float ax = t.amplitudeX > 0.0f ? t.amplitudeX : 0.0f;
        const float ay = t.amplitudeY > 0.0f ? t.amplitudeY : 0.0f;
        const float longest = ax > ay ? ax : ay;
        if (longest > 0.0f)
        {
            wantedX *= m_deviationAmp / longest;
            wantedY *= m_deviationAmp / longest;
        }
        else
        {
            wantedX = wantedY = 0.0f;
        }
        float hold = m_holdScale;
        if (deviationHoldRemovesAll)
        {
            // A hold stops all the sway, whatever sway.holdStrength says: the eased hold goes to 0.
            const float kept = clamp01(t.holdStrength);
            hold = kept < 1.0f ? (hold - kept) / (1.0f - kept) : 1.0f;
            hold = clamp01(hold);
        }
        else if (hold < 1.0f && deviationFloor > 0.0f && m_deviationAmp > 0.0f)
        {
            // A hold calms the sway, but not below the floor (while the deviation itself is above it).
            const float floorShare = (deviationFloor < m_deviationAmp ? deviationFloor : m_deviationAmp)
                                     / m_deviationAmp;
            if (hold < floorShare)
                hold = floorShare;
        }
        scale = m_fade * hold * suppressionSwayFactor();
    }
    const float offsetX = wantedX * scale;
    const float offsetY = wantedY * scale;
    const float moveX = offsetX - m_offsetX;
    const float moveY = offsetY - m_offsetY;
    m_offsetX = offsetX;
    m_offsetY = offsetY;

    // The soldier turns one unit of mouse look into phy-soldier-look-factor degrees, times the
    // weapon's mouse speed modifier.
    static const float* const lookFactorX = Vars::getFloat("phy-soldier-look-factor-x", 5.0f);
    static const float* const lookFactorY = Vars::getFloat("phy-soldier-look-factor-y", 5.0f);
    float speedMod = weapon->getMouseSpeedMod();
    if (!(speedMod > 0.0f))
        speedMod = 1.0f;
    if (*lookFactorX > 0.0f)
        deliver(input, io::PIMouseLookX, moveX / (*lookFactorX * speedMod), m_carryX);
    if (*lookFactorY > 0.0f)
        deliver(input, io::PIMouseLookY, moveY / (*lookFactorY * speedMod), m_carryY);
}

DefaultSwayCompTemplate::DefaultSwayCompTemplate()
    : pattern(SwayPattern_Vertical)
    , amplitudeX(0.0f)
    , amplitudeY(0.0f)
    , period(3.0f)
    , amplitudeXMin(-1.0f)
    , amplitudeYMin(-1.0f)
    , periodRandom(0.0f)
    , angleMin(0.0f)
    , angleMax(0.0f)
    , angleEachLobe(false)
    , onlyWhenZoomed(true)
    , fadeIn(0.5f)
    , holdTime(0.0f)
    , holdCooldown(4.0f)
    , holdMinMeter(0.25f)
    , holdStrength(0.0f)
    , holdFadeTime(1.0f)
    , holdZoomFactor(0.0f)
    , holdZoomTime(-1.0f)
    , deployedBipodScale(1.0f)
    , poseScaleCrouchOverwrite(-1.0f)
    , poseScaleProneOverwrite(-1.0f)
    , m_refCount(1)
{
}

DefaultSwayCompTemplate::~DefaultSwayCompTemplate()
{
}

void DefaultSwayCompTemplate::addRef() { ++m_refCount; }
int DefaultSwayCompTemplate::getRef() { return m_refCount; }

int DefaultSwayCompTemplate::release()
{
    const int remaining = --m_refCount;
    if (remaining == 0)
        delete this;
    return remaining;
}

void* DefaultSwayCompTemplate::queryInterface(unsigned int iid) const
{
    DefaultSwayCompTemplate* const self = const_cast<DefaultSwayCompTemplate*>(this);
    if (iid == IID_IBase || iid == IID_IObjectTemplateComponent || iid == IID_IWeaponCompTemplate)
        return static_cast<IWeaponCompTemplate*>(self);
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    return 0;
}

unsigned int DefaultSwayCompTemplate::getClassID() const
{
    return CID_DefaultSwayCompTemplate;
}

unsigned int DefaultSwayCompTemplate::getInterfaceID()
{
    return IID_IWeaponSwayCompTemplate;
}

IObjectComponent* DefaultSwayCompTemplate::createComponent()
{
    return new DefaultSwayComp(this);
}

void DefaultSwayCompTemplate::objectCreated(IObject*) {}
void DefaultSwayCompTemplate::objectDestroyed(IObject*) {}
void DefaultSwayCompTemplate::setTemplate(IObjectTemplate*) {}

void* DefaultSwayCompTemplate::queryImplementation(unsigned int classId)
{
    return classId == CID_DefaultSwayCompTemplate ? this : 0;
}

// Writes the authored values back as console script.
bool DefaultSwayCompTemplate::makeScript(io::IStream* stream)
{
    std::ostringstream script;
    if (pattern != SwayPattern_Vertical)
        script << "ObjectTemplate.sway.pattern " << pattern << std::endl;
    writeSetting(script, "amplitudeX", amplitudeX, 0.0f);
    writeSetting(script, "amplitudeY", amplitudeY, 0.0f);
    writeSetting(script, "period", period, 3.0f);
    writeSetting(script, "amplitudeXMin", amplitudeXMin, -1.0f);
    writeSetting(script, "amplitudeYMin", amplitudeYMin, -1.0f);
    writeSetting(script, "periodRandom", periodRandom, 0.0f);
    writeSetting(script, "angleMin", angleMin, 0.0f);
    writeSetting(script, "angleMax", angleMax, 0.0f);
    if (angleEachLobe)
        script << "ObjectTemplate.sway.angleEachLobe 1" << std::endl;
    if (!onlyWhenZoomed)
        script << "ObjectTemplate.sway.onlyWhenZoomed 0" << std::endl;
    writeSetting(script, "fadeIn", fadeIn, 0.5f);
    writeSetting(script, "holdTime", holdTime, 0.0f);
    writeSetting(script, "holdCooldown", holdCooldown, 4.0f);
    writeSetting(script, "holdMinMeter", holdMinMeter, 0.25f);
    writeSetting(script, "holdStrength", holdStrength, 0.0f);
    writeSetting(script, "holdFadeTime", holdFadeTime, 1.0f);
    writeSetting(script, "holdZoomFactor", holdZoomFactor, 0.0f);
    writeSetting(script, "holdZoomTime", holdZoomTime, -1.0f);
    writeSetting(script, "deployedBipodScale", deployedBipodScale, 1.0f);
    writeSetting(script, "poseScaleCrouchOverwrite", poseScaleCrouchOverwrite, -1.0f);
    writeSetting(script, "poseScaleProneOverwrite", poseScaleProneOverwrite, -1.0f);

    const std::string text = script.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.length())) == text.length();
}

} // namespace world
} // namespace hfe
} // namespace dice
