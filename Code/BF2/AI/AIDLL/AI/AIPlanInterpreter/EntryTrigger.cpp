// EntryTrigger (attested TU `EntryTrigger.cpp`, split out of BAPEntries.cpp by S0). Recovered from
// libaidll.so (Linux 1.5.3153, ia-32): the soldier entry for BAPATrigger (statement type 11). Package B; see docs/macos-ai-behaviour-plan.md.
// execute's flags follow the BotScript convention: `ok` (the step ran) and `done` (finished; with
// ok == false the statement failed).

// static init: ELF 0x2C7270 (__tcf_0 0x2C72D0, _GLOBAL__I 0x2C7300): <iostream>'s Init object only.
#include <iostream>
#include <cmath>
#include <cstdio>

#include "EntryTrigger.h"

#include "InfanteryControl.h"
#include "../AIUtils/DecisionArithmetic.h"
#include "../Main/AISettingsInterfaces.h"
#include "../Main/CommonSingletonServer.h"
#include "../Main/IBotManager.h"
#include "../Main/SniperTuning.h"            // [CHOSEN, not recovered] mod/bot-sniper
#include "../AIBot/BotMain.h"
#include "../AIBotActionPlan/BAPATrigger.h"
#include "../AIBotActionPlan/BAPCondition.h"
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/IPIUnit.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../../../AIInterface/BFKnowledge/BFTimer.h"
#include "../../../../IO/Input/PlayerInput.h"
#include "../../../../Math/Vec3.h"

namespace dice {
namespace hfe {
namespace ai {

EntryTrigger::EntryTrigger()
{
}

EntryTrigger::~EntryTrigger()
{
}

int EntryTrigger::getTargetId()
{
    return 11;
}

namespace {

inline Information* lookup(unsigned int handle)
{
    return informationManager->getInformation(handle);
}

// [CHOSEN, not recovered] mod/bot-sniper: DICE's sniper test (zoom weapon, sniper kit) for a
// direct-fire weapon.
inline bool isSniperShotWeapon(WeaponInfo* weapon, Bot* bot)
{
    return weapon->getWeaponZoom() != io::PINone && bot->getSpawnKit() == 1
           && weapon->getExplosionRadius() == 0.0f;
}

// [CHOSEN, not recovered] mod/bot-sniper: the pose a sniper fires from. aiSettings.sniperFirePose
// 1 = crouch, 2 = prone, 0 = auto: the weapon's AI firing pose when it is crouching or lying,
// otherwise crouch. Auto does not test whether prone has a line of sight (no such test exists in
// the AI), so a template that asks for standing gets the safer crouch.
inline SoldierPose sniperFirePose(WeaponInfo* weapon)
{
    const int choice = sniperTuning().firePose;
    if (choice == 1)
        return SPCrouching;
    if (choice == 2)
        return SPLying;
    const SoldierPose templatePose = weapon->getFiringPose();
    return templatePose == SPLying || templatePose == SPCrouching ? templatePose : SPCrouching;
}

} // namespace

// ELF 0x2C6900. Presses the statement's input once the start condition holds and releases it on the
// stop condition (or right away for a one-shot trigger: m_flag false finishes on the press). For
// weapon-select inputs it finishes as soon as that weapon is active. For PIFire/PIAltFire it first
// puts the soldier into the weapon's firing pose (crouching against a lying target closer than
// `range`) and tunes the weapon's bot skill: 1 for thrown or guided weapons, otherwise
// 1 - (1 - skill) * {0.5 direct fire, 0.8 explosive from a vehicle, 0.4 explosive on foot}, with
// direct fire at an occupied human vehicle left at the raw skill; the scale is 3 against an
// object flagged 0x10 by a secondary non-0x80 object (the image's flag tests on Information +4).
bool EntryTrigger::execute(BotScript* script, Bot* bot, bool& ok, bool& done)
{
    static float range = 1.0f;   // ELF 0x4BDAA4 (.data), compared with a squared XZ distance

    BAPATrigger* trigger = static_cast<BAPATrigger*>(script);
    BotMain* botMain = static_cast<BotMain*>(bot);
    int type = trigger->m_input;
    Information* info = lookup(bot->getCurrentEquipment());
    IPIArmament* armament = info->getArmament();
    WeaponInfo* weapon = 0;
    if (armament != 0 && armament->getActiveWeapon() != -1)
        weapon = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(armament->getActiveWeapon()));

    const io::PlayerInput* input = bot->getInput();
    bool moving = false;
    if (infantry_detail::inputValue(input, io::PIThrottle) != 0.0f
        || infantry_detail::inputValue(input, io::PIYaw) != 0.0f
        || infantry_detail::inputValue(input, io::PISprint) != 0.0f)
        moving = true;
    bool isFire = false;
    if (type == io::PIFire || type == io::PIAltFire)
        isFire = true;
    bool allowPress = true;
    if (isFire && botMain->botInPoseTransition())
        allowPress = false;

    if (weapon != 0)
    {
        if (static_cast<unsigned int>(type - io::PIWeaponSelect1) < 8)
        {
            if (weapon->getWeaponActivate() == type)
            {
                ok = true;
                done = true;
                return true;
            }
            if (trigger->m_started)
            {
                ok = true;
                done = false;
                return true;
            }
        }
        else if (weapon->getWeaponZoom() == type)
        {
            if (moving)
                return true;
        }
        else if (isFire)
        {
            bool poseFallback = false;   // [CHOSEN, not recovered] mod/bot-sniper
            if (!moving && weapon->getWeaponType() != 4)
            {
                SoldierPose pose = SPStanding;
                if (info->isOfType(ITSoldier))
                {
                    pose = weapon->getFiringPose();
                    if (armament->getActiveWeapon() == 0
                        || (bot->getFiringTarget() != static_cast<unsigned int>(-1) && weapon->getWeaponType() == 3))
                    {
                        Vec2 own;
                        own.x = own.y = 0.0f;
                        Vec2 other;
                        other.x = other.y = 0.0f;
                        vec3ToVec2XZ(info->getPosition(), own);
                        Information* target = lookup(bot->getFiringTarget());
                        if (target != 0)
                        {
                            vec3ToVec2XZ(target->getPosition(), other);
#if DEDICATED && !defined(_MSC_VER)
                            if (decision_arithmetic::closeTarget(other.x, other.y, own.x, own.y, range)
                                && target->getSoldierPose() == SPLying)
#else
                            const float dx = other.x - own.x;
                            const float dy = other.y - own.y;
                            if (dy * dy + dx * dx < range && target->getSoldierPose() == SPLying)
#endif
                                pose = SPCrouching;
                        }
                    }
                    // [CHOSEN, not recovered] mod/bot-sniper: a sniper fires crouched or prone,
                    // never standing (aiSettings.sniperFirePose; see sniperFirePose below).
                    if (isSniperShotWeapon(weapon, bot) && sniperTuning().steadyShot)
                    {
                        pose = sniperFirePose(weapon);
                        // [CHOSEN, not recovered] mod/bot-sniper: a bot that has held its fire
                        // longer than sniperPoseWaitMax without getting down asks for crouch
                        // instead (prone can be blocked by slopes or cover).
                        const SniperShotInfo& held = weapon->getWeapon()->getSniperShotInfo();
                        const SoldierPose now = info->getSoldierPose();
                        if (pose == SPLying && now != SPLying && now != SPCrouching && held.zoomWaitSince >= 0.0
                            && static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime()
                                       - held.zoomWaitSince
                                   >= static_cast<double>(sniperTuning().poseWaitMax))
                        {
                            pose = SPCrouching;
                            poseFallback = true;
                        }
                    }
                }
                const SoldierPose current = info->getSoldierPose();
                if (current != SPSwimming && current != pose)
                    bot->requestSoldierPose(pose, false);
            }

            Information* target = lookup(bot->getFiringTarget());
            float skill = static_cast<IAISettings*>(CommonSingletonServer::m_iaiSettings)->getBotSkill();
            bool humanVehicle = false;
            if (target != 0 && target->getAIObject() != 0
                && IBotManager::instance->getBot(target->getAIObject()) == 0
                && target->getUnit() != 0 && target->getUnit()->isOccupied())
                humanVehicle = true;
            // [CHOSEN, not recovered] mod/bot-sniper: retail evaluates this sniper test and drops
            // getMaxRange(). The mod uses it for a range-normalized spread: the deviation is
            // scaled by ref / clamp(d, ref, holdDistance), so a sniper shot out to its preferred
            // range has the angular hit chance of a shot at `ref` (30 m). Every other weapon gets
            // scale 1, written on every fire trigger so no stale value survives a weapon change.
            // Starts from the stored info so the aiming action's aim fields survive the reset.
            SniperShotInfo sniperShot = weapon->getWeapon()->getSniperShotInfo();
            sniperShot.scale = 1.0f;
            sniperShot.distance = -1.0f;
            sniperShot.holdDistance = -1.0f;
            if (weapon->getWeaponZoom() != io::PINone && bot->getSpawnKit() == 1)
            {
                const float maxRange = weapon->getMaxRange();
                if (target != 0 && weapon->getExplosionRadius() == 0.0f)
                {
                    const SniperTuning& tuning = sniperTuning();
                    const float minRange = weapon->getMinRange();
                    const float holdDistance =
                        minRange + (maxRange - minRange) * weapon->getOptimalRangePercentage() * 0.01f;
                    const Vec3& from = info->getPosition();
                    const Vec3& to = target->getPosition();
                    const float dx = to.x - from.x;
                    const float dy = to.y - from.y;
                    const float dz = to.z - from.z;
                    const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
                    const float reference = tuning.referenceRange;
                    float clamped = distance < holdDistance ? distance : holdDistance;
                    if (clamped < reference)
                        clamped = reference;
                    if (tuning.accuracyFix && reference > 0.0f)
                        sniperShot.scale = reference / clamped;
                    sniperShot.distance = distance;
                    sniperShot.holdDistance = holdDistance;

                    // [CHOSEN, not recovered] mod/bot-sniper: retail presses fire while the zoom
                    // input is still bringing the scope up (and again after zoomOutAfterFire), so
                    // many sniper shots leave with the unzoomed spread. Hold the press until the
                    // weapon is zoomed: a sniper never fires unzoomed at a target at or beyond
                    // referenceRange. No wait for a closer target or a bot that is not on foot.
                    // A wait longer than zoomWaitMax keeps holding and is only counted for the
                    // log (zoomTimeouts). With steadyShot the bot must also stand still in its
                    // sniper fire pose (crouch or prone, requested above): stop, pose, zoom
                    // (retail zooms only while not moving), fire. Only the fire press is held;
                    // movement is left to the plan, so a bot that keeps moving or loses the
                    // target simply does not fire and never freezes.
                    sniperShot.zoomed = weapon->isZoomed();
                    sniperShot.ownPose = static_cast<int>(info->getSoldierPose());
                    const bool onFootLong = info->isOfType(ITSoldier) && distance >= reference;
                    bool notSteady = false;
                    if (tuning.steadyShot && onFootLong)
                    {
                        // [CHOSEN, not recovered] mod/bot-sniper: crouched or prone both count as
                        // the sniper fire pose (the preferred pose is still requested above).
                        const SoldierPose ownPose = info->getSoldierPose();
                        notSteady = moving || (ownPose != SPCrouching && ownPose != SPLying);
                        // [CHOSEN, not recovered] mod/bot-sniper: standing fallback. A sniper
                        // still standing after holding for sniperStandFallbackTime seconds may fire
                        // standing, but only stationary (and zoomed, gated below).
                        if (notSteady && !moving && tuning.standFallbackTime > 0.0f
                            && sniperShot.zoomWaitSince >= 0.0
                            && static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime()
                                       - sniperShot.zoomWaitSince
                                   >= static_cast<double>(tuning.standFallbackTime))
                        {
                            notSteady = false;
                            if (!sniperShot.standFallbackActive)
                                ++sniperShot.standFallbacks;
                            sniperShot.standFallbackActive = true;
                        }
                        else
                        {
                            sniperShot.standFallbackActive = false;
                        }
                    }
                    if (poseFallback && !sniperShot.poseFallbackActive)
                        ++sniperShot.poseFallbacks;
                    sniperShot.poseFallbackActive = poseFallback;
                    const double stopNow =
                        static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
                    // [CHOSEN, not recovered] mod/bot-sniper: bounded forced stop. A sniper that
                    // holds fire because it is moving gets its movement inputs zeroed (by
                    // BAPAMergeSoldierInputs, which writes them) for at most stopTime seconds, so
                    // it can take its fire pose, zoom and shoot; then the plan moves it again and
                    // no new stop starts before the cooldown ends. A target under the reference
                    // range or a bot that is not on foot ends the stop at once; a lost target ends
                    // it in BAPAMergeSoldierInputs (no firing target).
                    if (!onFootLong)
                        sniperShot.forcedStopUntil = -1.0;
                    else if (tuning.steadyShot && moving && tuning.stopTime > 0.0f
                             && stopNow >= sniperShot.forcedStopUntil
                             && stopNow >= sniperShot.stopCooldownUntil)
                    {
                        sniperShot.forcedStopUntil = stopNow + static_cast<double>(tuning.stopTime);
                        sniperShot.stopCooldownUntil =
                            sniperShot.forcedStopUntil + static_cast<double>(tuning.stopCooldown);
                        ++sniperShot.forcedStops;
                    }
                    // [CHOSEN, not recovered] mod/bot-sniper: while the stop is active, zero the
                    // movement inputs here too; other statements can write them after
                    // BAPAMergeSoldierInputs, and this trigger runs every tick while firing.
                    if (onFootLong && stopNow < sniperShot.forcedStopUntil)
                    {
                        io::PlayerInput* stopInput = bot->getInput();
                        stopInput->setInput(io::PIThrottle, 0.0f);
                        stopInput->setInput(io::PIYaw, 0.0f);
                        stopInput->setInput(io::PISprint, 0.0f);
                    }
                    if (onFootLong && ((tuning.waitForZoom && !sniperShot.zoomed) || notSteady))
                    {
                        const double now = stopNow;
                        if (sniperShot.zoomWaitSince < 0.0)
                        {
                            sniperShot.zoomWaitSince = now;
                            sniperShot.zoomWaitCounted = false;
                            ++sniperShot.heldFires;
                        }
                        if (!sniperShot.zoomWaitCounted
                            && now - sniperShot.zoomWaitSince >= static_cast<double>(tuning.zoomWaitMax))
                        {
                            sniperShot.zoomWaitCounted = true;
                            ++sniperShot.zoomTimeouts;
                        }
                        allowPress = false;

                        // [CHOSEN, not recovered] mod/bot-sniper: some plans never press zoom for
                        // a stationary sniper (the last round had M24 bots waiting up to 111 s). Once
                        // the bot is steady (stationary, in fire pose or stand fallback) and has
                        // waited longer than sniperZoomPressAfter for the zoom alone, press the
                        // weapon's own zoom input for one tick, then wait 2 s before trying again
                        // (never pressed while zoomed, so it does not toggle the zoom back out).
                        const int zoomInput = weapon->getWeaponZoom();
                        if (!notSteady && !sniperShot.zoomed && tuning.zoomPressAfter > 0.0f
                            && zoomInput >= 0 && zoomInput < io::PINone)
                        {
                            if (sniperShot.zoomOnlySince < 0.0)
                                sniperShot.zoomOnlySince = now;
                            if (now - sniperShot.zoomOnlySince >= static_cast<double>(tuning.zoomPressAfter)
                                && now - sniperShot.lastZoomPress >= 2.0)
                            {
                                bot->getInput()->setInput(static_cast<io::PlayerInputMap>(zoomInput), 1.0f);
                                sniperShot.lastZoomPress = now;
                                sniperShot.zoomPressHeld = true;
                                ++sniperShot.zoomPresses;
                            }
                            else if (sniperShot.zoomPressHeld)
                            {
                                bot->getInput()->setInput(static_cast<io::PlayerInputMap>(zoomInput), 0.0f);
                                sniperShot.zoomPressHeld = false;
                            }
                        }
                        else
                        {
                            sniperShot.zoomOnlySince = -1.0;
                            if (sniperShot.zoomPressHeld && zoomInput >= 0 && zoomInput < io::PINone)
                                bot->getInput()->setInput(static_cast<io::PlayerInputMap>(zoomInput), 0.0f);
                            sniperShot.zoomPressHeld = false;
                        }
                    }
                    else
                    {
                        sniperShot.zoomWaitSince = -1.0;
                        // [CHOSEN, not recovered] mod/bot-sniper: no wait, so no own zoom press.
                        sniperShot.zoomOnlySince = -1.0;
                        if (sniperShot.zoomPressHeld)
                        {
                            const int zoomInput = weapon->getWeaponZoom();
                            if (zoomInput >= 0 && zoomInput < io::PINone)
                                bot->getInput()->setInput(static_cast<io::PlayerInputMap>(zoomInput), 0.0f);
                            sniperShot.zoomPressHeld = false;
                        }
                    }
                }
            }
            weapon->getWeapon()->setSniperShotInfo(sniperShot);
            if (!weapon->getIsThrown())
            {
                if (weapon->getExplosionRadius() == 0.0f)
                {
                    if (!humanVehicle)
#if DEDICATED && !defined(_MSC_VER)
                        skill = decision_arithmetic::skill(skill, 0.5f);
#else
                        skill = 1.0f - (1.0f - skill) * 0.5f;
#endif
                }
                else if (!info->isOfType(ITSoldier))
                {
#if DEDICATED && !defined(_MSC_VER)
                    skill = decision_arithmetic::skill(skill, 0.8f);
#else
                    skill = 1.0f - (1.0f - skill) * 0.8f;
#endif
                }
                else
                {
#if DEDICATED && !defined(_MSC_VER)
                    skill = decision_arithmetic::skill(skill, 0.4f);
#else
                    skill = 1.0f - (1.0f - skill) * 0.4f;
#endif
                }
            }
            else
            {
                skill = 1.0f;
            }
            if (weapon->getWeaponGuidanceType() != 0)
                skill = 1.0f;
            float scale = 1.0f;
            bool apply = true;
            if (!info->isOfType(ITAir))
            {
                if (target == 0)
                    apply = false;
                else if (target->isOfType(ITAir) && !info->isPrimary()
                         && !info->isOfType(ITNaval))
                    scale = 3.0f;
            }
            if (apply)
                weapon->setBotSkill(skill, bot->getFiringTargetTime(), scale);
        }
    }

    const double now = static_cast<IBFTimer*>(CommonSingletonServer::m_iBFTimer)->getGameTime();
    if (now < trigger->m_endTime)
        return true;
    io::PlayerInput* writable = bot->getInput();
    if (trigger->m_stopCondition != 0 && trigger->m_stopCondition->evaluate(bot))
    {
        // inlined setInput in the image
        writable->setInput(static_cast<io::PlayerInputMap>(type), 0.0f);
        trigger->m_started = false;
        ok = true;
        done = true;
        return true;
    }
    if (!trigger->m_started || !trigger->m_flag)
    {
        if (allowPress && trigger->m_startCondition->evaluate(bot))
        {
            writable->setInput(static_cast<io::PlayerInputMap>(trigger->m_input), 1.0f);
            trigger->m_started = true;
            ok = true;
            done = !trigger->m_flag;
            return true;
        }
        writable->setInput(static_cast<io::PlayerInputMap>(trigger->m_input), 0.0f);
        trigger->m_started = false;
        ok = true;
        done = false;
        return true;
    }
    writable->setInput(static_cast<io::PlayerInputMap>(trigger->m_input), 0.0f);
    trigger->m_started = false;
    ok = true;
    done = true;
    return true;
}

} // namespace ai
} // namespace hfe
} // namespace dice
