// C4 pattern: places or detonates the bot's C4 (AI/AIDLL/AI/AIBotBehaviourPattern/BBPC4.cpp in the
// image). Recovered from libaidll.so (Linux 1.5.3153, ia-32, symbols); every body carries its ELF
// address.
//
// static init: ELF 0x235010 (__tcf_0 0x235070, _GLOBAL__I 0x2350A0): the <iostream> guard object only.

#include "BBPC4.h"

#include "../AIBot/BotMain.h"
#include "../AIBotActionPlan/BAPAIdle.h"
#include "../AIBotActionPlan/BAPAPlaceC4.h"
#include "../AIBotActionPlan/BAPAResetControls.h"
#include "../AIBotActionPlan/BAPATrigger.h"
#include "../AIBotActionPlan/BAPCombinerSerial.h"
#include "../AIBotActionPlan/BAPConFalse.h"
#include "../AIBotActionPlan/BAPConNot.h"
#include "../AIBotActionPlan/BAPConTime.h"
#include "../AIBotActionPlan/BAPConTrue.h"
#include "../AIBotActionPlan/BAPConWeaponDetonatorIsActive.h"
#include "../AIBotActionPlan/BAPFlowCIf.h"
#include "../AIBotActionPlan/BAPIWFire.h"
#include "../AIBotActionPlan/BAPVariable.h"
#include "../AIKnowledge/Information.h"
#include "../Main/InformationManager.h"
#include "../AIKnowledge/IPIArmament.h"
#include "../AIKnowledge/WeaponInfo.h"
#include "../AIUtils/WeaponInfoManager.h"
#include "../AIPlanInterpreter/BAPContext.h"
#include "../AIPlanInterpreter/BotScriptDebugger.h"
#include "../AIUtils/checkPointer.h"
#include "../Main/AISettingsInterfaces.h"
#include "../Main/CommonSingletonServer.h"
// [CHOSEN, not recovered] Personal mod: walk-to-spot C4 and claymore / AT mine plans.
#include "../AIBotActionPlan/BAPALookAtPoint.h"
#include "../AIBotActionPlan/BAPAMoveToFinding.h"
#include "../AIKnowledge/IPIControlInfo.h"
#include "../AIKnowledge/IPIMobile.h"
#include "../Main/BotMines.h"
#include "../AIBotActionPlan/BAPAAimAtObject.h"
#include "../AIBotActionPlan/BAPAMoveToObjectFinding.h"
#include "../AIBotActionPlan/BAPASoldierPose.h"
#include "../AIKnowledge/IPIPhysical.h"

#include <iostream>

namespace dice {
namespace hfe {
namespace ai {

namespace {

void dropPlan(Bot* bot)
{
    delete bot->getPlan();
    bot->setPlan(0);
}

// One weapon key as the image builds it inline every time: a trigger of the key that starts at
// once (BAPConTrue) and never stops by condition (BAPConFalse), with the key's control bit
// (1 << key, sign-extended from int) and no repeat time. The key is read twice, for the controls
// and for the input map (right-to-left argument order: the controls' read comes first).
BAPATrigger* newKeyTrigger(const WeaponInfo* weapon, int (WeaponInfo::*key)() const, int patternId, bool flag)
{
    return checkPointer(new BAPATrigger(static_cast<io::PlayerInputMap>((weapon->*key)()),
                                        checkPointer(new BAPConTrue()), checkPointer(new BAPConFalse()),
                                        static_cast<int>(1u << (weapon->*key)()), patternId, 0.0, flag));
}

} // namespace

// ELF 0x2321F0 (C2) / 0x232370 (C1): BBPPattern(), +0x08 = id, +0x0C = checkPointer(new[getMaxNBots]).
BBPC4::BBPC4(int id)
    : BBPPattern()
{
    m_id = id;
    m_perBot = checkPointer(new unsigned int[static_cast<IAISettings*>(CommonSingletonServer::m_iaiSettings)->getMaxNBots()]);

    // [CHOSEN, not recovered] Personal mod per-bot plan state (BBPC4.h).
    const int count = static_cast<IAISettings*>(CommonSingletonServer::m_iaiSettings)->getMaxNBots();
    m_mode = checkPointer(new int[count]());
    m_spot = checkPointer(new Vec3[count]());
    m_facing = checkPointer(new Vec3[count]());
    m_mineWeapon = checkPointer(new int[count]());
    m_planMode = checkPointer(new int[count]());
    m_ambush = checkPointer(new botmines::AmbushPlan[count]());
}

// ELF 0x2324F0 (D2) / 0x232540 (D1) / 0x232590 (D0): delete[] +0x0C when set, then ~BBPPattern.
BBPC4::~BBPC4()
{
    if (m_perBot)
        delete[] m_perBot;
    delete[] m_mode;
    delete[] m_spot;
    delete[] m_facing;
    delete[] m_mineWeapon;
    delete[] m_planMode;
    delete[] m_ambush;
}

// ELF 0x232620 (listing). Builds, under a BAPIWFire(bot, -1, true, false, 4, -1, ..) wrapper,
//   serial { reset controls, trigger(activate key of the C4 slot 4 weapon),
//            if (detonator [not] active) trigger(alt-fire key), idle 0.7 s, trigger(fire key),
//            [trigger(activate key of the slot 2 weapon)], place C4 (type 0, target) }
// m_placed (init's bool) selects the variant: placed: the alt-fire key when the detonator is NOT
// active and BAPAPlaceC4(.., false); not placed: when it IS active and BAPAPlaceC4(.., true).
// The script context is cleared first, also when the current plan of this pattern is kept, and the
// equipment handle is read once without use; as compiled. Returns 0 without equipment, unit, mobile
// or a slot 4 weapon. The bot's controls are reset after the plan is built.
BotScript* BBPC4::createPlan(Bot* bot)
{
    if (!m_initiated[bot->getBotId()])
    {
        // 0x234F98
        if (bot->getDebugger())
            static_cast<BotScriptDebugger*>(bot->getDebugger())->clear();
        bot->getScriptContext()->clear();
        if (bot->getPlan())
            dropPlan(bot);
        return 0;
    }

    if (bot->getDebugger())
        static_cast<BotScriptDebugger*>(bot->getDebugger())->clear();
    BAPContext* const context = bot->getScriptContext();
    context->clear();
    bot->getCurrentEquipment();   // 0x232692, result unused

    // [CHOSEN, not recovered] Personal mod: a plan of another mode (mine walk, C4 walk, retail) is
    // replaced instead of kept, so a pending detonation never waits for a mine walk to end.
    const unsigned int botId = bot->getBotId();
    if (bot->hasPlan() && static_cast<BAPStatement*>(bot->getPlan())->getPatternId() == m_id
        && m_planMode[botId] == m_mode[botId])
        return bot->getPlan();   // 0x234F73
    if (bot->getPlan())
        dropPlan(bot);           // 0x234F48
    m_planMode[botId] = m_mode[botId];
    if (m_mode[botId] == 2)
        return createMinePlan(bot);
    if (m_mode[botId] == 3)
        return createAmbushPlan(bot);

    Information* const equipment = informationManager->getInformation(bot->getCurrentEquipment());
    if (!equipment || !equipment->getUnit() || !equipment->getMobile())
        return 0;
    IPIArmament* const armament = equipment->getArmament();
    WeaponInfo* const c4 = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(4));   // 0x23274B
    if (!c4)
        return 0;

    BAPATrigger* const activate = newKeyTrigger(c4, &WeaponInfo::getWeaponActivate, m_id, false);   // 0x232880
    BAPCombinerSerial* const serial = checkPointer(new BAPCombinerSerial(m_id, -1));
    serial->addStatement(checkPointer(new BAPAResetControls(true, true, true, m_id)));
    // [CHOSEN, not recovered] Personal mod: walk to the chosen spot before arming the charge, so it
    // lies toward the enemy side and the bot is not standing on its own flag charge.
    if (m_mode[botId] == 1 && !m_placed && equipment->getControlInfo())
    {
        IPIMobile* const mobile = equipment->getMobile();
        serial->addStatement(checkPointer(new BAPAMoveToFinding(bot, m_spot[botId], mobile->getMaxSpeed(),
                                                                mobile->getMaxSpeed(), 0,
                                                                equipment->getControlInfo()->getDriveControls(),
                                                                m_id, 0.0f, 0.0f)));
    }
    serial->addStatement(checkPointer(activate));   // checkPointer'd a second time (0x232945)

    // 0x23296B: the plan variable of the C4 weapon (inline BAPVariable, then list insert at begin).
    BAPVariable<WeaponInfo*>* const weaponVariable = checkPointer(new BAPVariable<WeaponInfo*>(context, c4));
    context->addVariable(weaponVariable);

    BAPFlowCIf* detonate;
    BAPAPlaceC4* place;
    if (m_placed)
    {
        // 0x232A02
        detonate = checkPointer(new BAPFlowCIf(
            checkPointer(new BAPConNot(checkPointer(new BAPConWeaponDetonatorIsActive(weaponVariable)))),
            newKeyTrigger(c4, &WeaponInfo::getWeaponAltFire, m_id, true), 0, m_id, true, false));
        place = checkPointer(new BAPAPlaceC4(0, m_target, false));
    }
    else
    {
        // 0x2340D0
        detonate = checkPointer(new BAPFlowCIf(checkPointer(new BAPConWeaponDetonatorIsActive(weaponVariable)),
                                               newKeyTrigger(c4, &WeaponInfo::getWeaponAltFire, m_id, true), 0, m_id, true,
                                               false));
        place = checkPointer(new BAPAPlaceC4(0, m_target, true));
    }
    // 0x232C55
    serial->addStatement(detonate);
    serial->addStatement(checkPointer(new BAPAIdle(checkPointer(new BAPConTime(0.7f, false, false, false)), 0ULL, m_id)));
    serial->addStatement(newKeyTrigger(c4, &WeaponInfo::getWeaponFire, m_id, true));
    serial->addStatement(place);

    WeaponInfo* const other = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(2));   // 0x232E9E
    if (other)
        serial->addStatement(newKeyTrigger(other, &WeaponInfo::getWeaponActivate, m_id, false));

    // 0x232FE2
    BAPIWFire* const root = checkPointer(new BAPIWFire(bot, 0xFFFFFFFFu, true, false, 4, -1, serial, m_id));
    root->setParent(this);   // +0x04 (BotScript::mpOwner)
    static_cast<BotMain*>(bot)->resetAllControls(true, true, true);
    return root;
}

// ELF 0x2325E0: m_initiated[bot->getBotId()] = true (BBPPattern +0x04), then +0x10/+0x14.
void BBPC4::init(Bot* bot, bool placed, AIStrategicObject* target)
{
    m_initiated[bot->getBotId()] = true;
    m_placed = placed;
    m_target = target;
    m_mode[bot->getBotId()] = 0;   // [CHOSEN, not recovered] personal mod: retail plan unless re-set
}

// [CHOSEN, not recovered] Personal mod: place the C4 after walking to `spot`.
void BBPC4::initC4At(Bot* bot, AIStrategicObject* target, const Vec3& spot)
{
    init(bot, false, target);
    m_mode[bot->getBotId()] = 1;
    m_spot[bot->getBotId()] = spot;
}

// [CHOSEN, not recovered] Personal mod: place a claymore / AT mine at `spot`, facing `facing`.
void BBPC4::initMine(Bot* bot, AIStrategicObject* target, int weaponIndex, const Vec3& spot, const Vec3& facing)
{
    init(bot, false, target);
    const unsigned int id = bot->getBotId();
    m_mode[id] = 2;
    m_spot[id] = spot;
    m_facing[id] = facing;
    m_mineWeapon[id] = weaponIndex;
}

// [CHOSEN, not recovered] Personal mod: walk to the spot, select the mine, look along the facing
// (a claymore fires toward where the bot looks; an AT mine is dropped in front), fire once, wait,
// then take the primary weapon (slot 2) back, as the C4 plan does. Same fire wrapper as C4, with
// the mine's armament index.
BotScript* BBPC4::createMinePlan(Bot* bot)
{
    const unsigned int id = bot->getBotId();
    Information* const equipment = informationManager->getInformation(bot->getCurrentEquipment());
    if (!equipment || !equipment->getUnit() || !equipment->getMobile() || !equipment->getControlInfo())
        return 0;
    IPIArmament* const armament = equipment->getArmament();
    if (!armament)
        return 0;
    WeaponInfo* const mine = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(m_mineWeapon[id]));
    if (!mine)
        return 0;

    IPIMobile* const mobile = equipment->getMobile();
    IPIControlInfo* const controls = equipment->getControlInfo();
    BAPCombinerSerial* const serial = checkPointer(new BAPCombinerSerial(m_id, -1));
    serial->addStatement(checkPointer(new BAPAResetControls(true, true, true, m_id)));
    serial->addStatement(checkPointer(new BAPAMoveToFinding(bot, m_spot[id], mobile->getMaxSpeed(), mobile->getMaxSpeed(),
                                                            0, controls->getDriveControls(), m_id, 0.0f, 0.0f)));
    serial->addStatement(newKeyTrigger(mine, &WeaponInfo::getWeaponActivate, m_id, false));
    serial->addStatement(checkPointer(new BAPAIdle(checkPointer(new BAPConTime(0.6f, false, false, false)), 0ULL, m_id)));
    Vec3 look = m_spot[id];
    look.x += m_facing[id].x * 8.0f;
    look.z += m_facing[id].z * 8.0f;
    look.y -= 0.5f;
    serial->addStatement(checkPointer(new BAPALookAtPoint(look, bot, 0.0f,
                                                          checkPointer(new BAPConTime(0.6f, false, false, false)),
                                                          controls->getLookControls(), m_id)));
    serial->addStatement(newKeyTrigger(mine, &WeaponInfo::getWeaponFire, m_id, true));
    serial->addStatement(checkPointer(new BAPAIdle(checkPointer(new BAPConTime(0.8f, false, false, false)), 0ULL, m_id)));
    WeaponInfo* const primary = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(2));
    if (primary)
        serial->addStatement(newKeyTrigger(primary, &WeaponInfo::getWeaponActivate, m_id, false));

    BAPIWFire* const root = checkPointer(new BAPIWFire(bot, 0xFFFFFFFFu, true, false, m_mineWeapon[id], -1, serial, m_id));
    root->setParent(this);
    static_cast<BotMain*>(bot)->resetAllControls(true, true, true);
    botmines::log(botmines::fmt("plan bot=%s id=%u weapon=%s spot=%.1f/%.1f/%.1f",
                                bot->getName().c_str(), id, mine->getName().c_str(),
                                m_spot[id].x, m_spot[id].y, m_spot[id].z));
    return root;
}

// [CHOSEN, not recovered] Personal mod: start a mine ambush (Main/BotMinesAmbush.h).
void BBPC4::initAmbush(Bot* bot, const botmines::AmbushPlan& plan)
{
    init(bot, false, 0);
    const unsigned int id = bot->getBotId();
    m_mode[id] = 3;
    m_ambush[id] = plan;
}

// [CHOSEN, not recovered] Personal mod. Road / claymore: select the mine, sprint to runTo, throw
// `count` mines looking at look[i], sprint to escape (claymore: then lie down a moment), primary back.
// Close: select the mine, sprint at the vehicle (BAPAMoveToObjectFinding sprints with a mine out),
// aim at it and throw once, sprint 15 m away from it, primary back. Same fire wrapper as C4.
BotScript* BBPC4::createAmbushPlan(Bot* bot)
{
    const unsigned int id = bot->getBotId();
    const botmines::AmbushPlan& plan = m_ambush[id];
    Information* const equipment = informationManager->getInformation(bot->getCurrentEquipment());
    if (!equipment || !equipment->getUnit() || !equipment->getMobile() || !equipment->getControlInfo())
        return 0;
    IPIArmament* const armament = equipment->getArmament();
    if (!armament)
        return 0;
    WeaponInfo* const mine = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(plan.weaponIndex));
    if (!mine)
        return 0;
    const bool c4 = plan.kind >= botmines::C4Bridge;

    IPIMobile* const mobile = equipment->getMobile();
    IPIControlInfo* const controls = equipment->getControlInfo();
    const float speed = mobile->getMaxSpeed();
    BAPContext* const context = bot->getScriptContext();
    BAPCombinerSerial* const serial = checkPointer(new BAPCombinerSerial(m_id, -1));
    serial->addStatement(checkPointer(new BAPAResetControls(true, true, true, m_id)));
    serial->addStatement(newKeyTrigger(mine, &WeaponInfo::getWeaponActivate, m_id, false));
    BAPVariable<WeaponInfo*>* weaponVariable = 0;
    if (c4)
    {
        // As the retail C4 placement: switch back from the detonator first when it is active.
        weaponVariable = checkPointer(new BAPVariable<WeaponInfo*>(context, mine));
        context->addVariable(weaponVariable);
        serial->addStatement(checkPointer(new BAPFlowCIf(checkPointer(new BAPConWeaponDetonatorIsActive(weaponVariable)),
                                                         newKeyTrigger(mine, &WeaponInfo::getWeaponAltFire, m_id, true), 0,
                                                         m_id, true, false)));
    }

    if (plan.kind == botmines::AmbushClose || plan.kind == botmines::C4Vehicle)
    {
        Information* const target = informationManager->getInformation(plan.target);
        float contact = 4.0f;
        if (target && target->getPhysical() && equipment->getPhysical())
            contact = target->getPhysical()->getSmallestRadius() + equipment->getPhysical()->getSmallestRadius() + 1.0f;
        // AT mine: throw from about 8 m; C4: walk up to it (sticky).
        const float reach = plan.kind == botmines::AmbushClose ? (contact > 8.0f ? contact : 8.0f) : contact;
        serial->addStatement(checkPointer(new BAPAMoveToObjectFinding(bot, plan.target, reach, speed, speed, 0,
                                                                      controls->getDriveControls(), m_id, 0, 0.0f, 1)));
        const Vec3 noOffset = { 0.0f, 0.0f, 0.0f };
        serial->addStatement(checkPointer(new BAPAAimAtObject(bot, plan.target, noOffset,
                                                              checkPointer(new BAPConTime(0.4f, false, false, false)),
                                                              controls->getAimControls(), m_id, false, 0, 0)));
        serial->addStatement(newKeyTrigger(mine, &WeaponInfo::getWeaponFire, m_id, true));
        serial->addStatement(checkPointer(new BAPAIdle(checkPointer(new BAPConTime(0.5f, false, false, false)), 0ULL, m_id)));
        serial->addStatement(checkPointer(new BAPAMoveToObjectFinding(bot, plan.target, 15.0f, speed, speed, 0,
                                                                      controls->getDriveControls(), m_id, 0, 15.0f, 2)));
    }
    else
    {
        serial->addStatement(checkPointer(new botmines::SprintMoveToFinding(bot, plan.stand[0], speed, speed,
                                                                            controls->getDriveControls(), m_id,
                                                                            botmines::sprintToSpotReason(plan.kind))));
        for (int i = 0; i < plan.count && i < 3; ++i)
        {
            if (i > 0)
                serial->addStatement(checkPointer(new BAPAMoveToFinding(bot, plan.stand[i], speed, speed, 0,
                                                                        controls->getDriveControls(), m_id, 0.0f, 0.0f)));
            serial->addStatement(checkPointer(new BAPALookAtPoint(plan.look[i], bot, 0.0f,
                                                                  checkPointer(new BAPConTime(0.5f, false, false, false)),
                                                                  controls->getLookControls(), m_id)));
            serial->addStatement(newKeyTrigger(mine, &WeaponInfo::getWeaponFire, m_id, true));
            serial->addStatement(checkPointer(new BAPAIdle(checkPointer(new BAPConTime(0.8f, false, false, false)), 0ULL, m_id)));
        }
        serial->addStatement(checkPointer(new botmines::SprintMoveToFinding(bot, plan.escape, speed, speed,
                                                                            controls->getDriveControls(), m_id,
                                                                            botmines::sprintEscapeReason(plan.kind))));
        if (plan.prone)
        {
            serial->addStatement(checkPointer(new BAPALookAtPoint(plan.faceAt, bot, 0.0f,
                                                                  checkPointer(new BAPConTime(0.6f, false, false, false)),
                                                                  controls->getLookControls(), m_id)));
            serial->addStatement(checkPointer(new BAPASoldierPose(SPLying, checkPointer(new BAPConTime(1.5f, false, false, false)),
                                                                  m_id, true)));
        }
    }

    if (c4 && plan.detonate)
    {
        // As the retail detonation: detonator up (alt fire unless active), wait 0.7 s, fire.
        serial->addStatement(checkPointer(new BAPFlowCIf(
            checkPointer(new BAPConNot(checkPointer(new BAPConWeaponDetonatorIsActive(weaponVariable)))),
            newKeyTrigger(mine, &WeaponInfo::getWeaponAltFire, m_id, true), 0, m_id, true, false)));
        serial->addStatement(checkPointer(new BAPAIdle(checkPointer(new BAPConTime(0.7f, false, false, false)), 0ULL, m_id)));
        serial->addStatement(newKeyTrigger(mine, &WeaponInfo::getWeaponFire, m_id, true));
        serial->addStatement(checkPointer(new BAPAIdle(checkPointer(new BAPConTime(0.3f, false, false, false)), 0ULL, m_id)));
    }

    WeaponInfo* const primary = WeaponInfoManager::m_instance->getInformation(armament->getWeapon(2));
    if (primary)
        serial->addStatement(newKeyTrigger(primary, &WeaponInfo::getWeaponActivate, m_id, false));

    const bool objectTarget = plan.kind == botmines::AmbushClose || plan.kind == botmines::C4Vehicle;
    BAPIWFire* const root = checkPointer(new BAPIWFire(bot, objectTarget ? plan.target : 0xFFFFFFFFu,
                                                       true, false, plan.weaponIndex, -1, serial, m_id));
    root->setParent(this);
    static_cast<BotMain*>(bot)->resetAllControls(true, true, true);
    botmines::log(botmines::fmt("ambush plan bot=%s id=%u kind=%s weapon=%s target=%u count=%d stand=%.1f/%.1f/%.1f escape=%.1f/%.1f/%.1f%s%s",
                                bot->getName().c_str(), id, botmines::ambushName(plan.kind), mine->getName().c_str(),
                                plan.target, plan.count, plan.stand[0].x, plan.stand[0].y, plan.stand[0].z,
                                plan.escape.x, plan.escape.y, plan.escape.z, plan.prone ? " prone" : "",
                                plan.detonate ? " blow-in-plan" : ""));
    return root;
}


} // namespace ai
} // namespace hfe
} // namespace dice
