// [CHOSEN, not recovered] Live fire-rate changes and the openbf2.stats.fireRate overlay. See
// FireRateOverrides.h.

#include "FireRateOverrides.h"

#include "FireComp.h"
#include "ExactFireRate.h"
#include "../GenericFireArm.h"
#include "../../FireCompTemplate.h"
#include "../../IObject.h"
#include "../../IObjectTemplate.h"
#include "../../IObjectTemplateComponent.h"
#include "../../IPlayer.h"
#include "../../../IGameLogic.h"
#include "../../../../Core/TempLog.h"   // [TEMP] openbf2.debug.log switch for the events log
#include "../../../GameLogic/Player.h"
#include "../../../Common/OpenBF2Channel.h"
#include "../../../TempFireRateLog.h"              // [TEMP] logPath and the debug switch
#include "../../../../Core/Ids.h"
#include "../../../../Core/System.h"
#include "../../../../Scene/Object/PlayerManager.h"
#include "../../../../Scene/Object/ObjectTypes/Base/ObjectTemplateManager.h"
#include "../../../../Scene/Object/ObjectTypes/Game/IPlayerControlObject.h"

#include <cctype>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>

namespace dice {
namespace hfe {
namespace firerateoverrides {

namespace {

using world::FireComp;
using world::FireCompTemplate;
using world::FireRate;

const int kMinRoundsPerMinute = 1;
const int kMaxRoundsPerMinute = 6000;

// One openbf2.sv.fireRate change, in the wire form (target code and rate).
struct Change
{
    unsigned char target;
    int           roundsPerMinute;
};

// The changes of one weapon and the rates it had before the first one.
struct WeaponChanges
{
    WeaponChanges() : originalRoundsPerMinute(0) {}
    std::string         name;                      // as the server named it
    int                 originalRoundsPerMinute;
    std::vector<int>    originalEntries;           // per-entry rates as loaded (0 = none)
    std::vector<Change> changes;                   // in order
};

typedef std::map<std::string, WeaponChanges> ChangeMap;   // key: lower-case template name

ChangeMap& changes()
{
    static ChangeMap value;
    return value;
}

std::string lowerCase(const std::string& text)
{
    std::string out(text);
    for (std::string::size_type i = 0; i < out.size(); ++i)
        out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(out[i])));
    return out;
}

bool isServerProcess()
{
    return gameLogic && gameLogic->isServer();
}

const char* modeName(int value)
{
    switch (value)
    {
    case 0:  return "single";
    case 1:  return "burst";
    case 2:  return "auto";
    default: return "?";
    }
}

std::string format(const char* pattern, ...)
{
    char buffer[512];
    va_list args;
    va_start(args, pattern);
    std::vsnprintf(buffer, sizeof(buffer), pattern, args);
    va_end(args);
    return std::string(buffer);
}

// ---- [TEMP] event log ----

// [TEMP] [RETIRE-WHEN: fire-rate-modes-verified] One line per change, reset, switch and mode message,
// next to the fire-rate summary file (tempfirerate::logPath, "-events" added). BF2_LOG_FIRERATE=0
// turns it off; openbf2.debug.log 0 / openbf2.sv.debug.log 0 silence it.
std::FILE* eventFile()
{
    static std::FILE* file = 0;
    static bool tried = false;
    if (!tried)
    {
        tried = true;
        std::string path = tempfirerate::logPath();
        if (!path.empty())
        {
            const std::string suffix = ".log";
            if (path.size() > suffix.size()
                && path.compare(path.size() - suffix.size(), suffix.size(), suffix) == 0)
                path.erase(path.size() - suffix.size());
            path += "-events.log";
            file = std::fopen(path.c_str(), "w");
        }
    }
    return file;
}

void event(const char* pattern, ...)
{
    if (!::dice::hfe::templog::enabled())   // [TEMP] TempFireRateLog.h undefines its macro at its end
        return;
    std::FILE* const file = eventFile();
    if (!file)
        return;
    char buffer[512];
    va_list args;
    va_start(args, pattern);
    std::vsnprintf(buffer, sizeof(buffer), pattern, args);
    va_end(args);
    std::fprintf(file, "[TEMP firerate-event] %s tick=%d %s\n", tempfirerate::sideName(),
                 WorldPref::getTickCount(), buffer);
    std::fflush(file);
}

// ---- Templates ----

// The fire template of a weapon template name; null when there is none.
FireCompTemplate* findFireTemplate(const std::string& name)
{
    if (!world::objectTemplateManager || name.empty())
        return 0;
    world::IObjectTemplate* const objectTemplate = world::objectTemplateManager->getTemplate(name);
    if (!objectTemplate)
        return 0;
    world::IObjectTemplateComponent* const component =
        objectTemplate->queryComponent(world::IID_IWeaponFireCompTemplate);
    if (!component)
        return 0;
    world::IObjectTemplateComponent* const typed = static_cast<world::IObjectTemplateComponent*>(
        component->queryInterface(world::IID_IObjectTemplateComponent));
    if (!typed)
        return 0;
    return static_cast<FireCompTemplate*>(typed->queryImplementation(world::CID_FireCompTemplate));
}

// The name of the weapon that owns a fire component; empty before the component has its firearm.
std::string weaponName(const FireComp& component)
{
    world::GenericFireArm* const firearm = component.ownerFireArm();
    if (!firearm || !firearm->getTemplate())
        return std::string();
    return firearm->getTemplate()->getName();
}

int entryCount(const FireCompTemplate& fireTemplate)
{
    return static_cast<int>(fireTemplate.getFireRates().size());
}

// Puts the loaded rates back, then every change in order. Repeating it gives the same result.
void replay(FireCompTemplate& fireTemplate, const WeaponChanges& weapon)
{
    if (weapon.originalRoundsPerMinute > 0)
        fireTemplate.setRoundsPerMinute(weapon.originalRoundsPerMinute);
    const int count = entryCount(fireTemplate);
    for (int i = 0; i < count; ++i)
    {
        const int original = i < static_cast<int>(weapon.originalEntries.size()) ? weapon.originalEntries[i] : 0;
        if (original > 0 || fireTemplate.getFireRateRoundsPerMinuteAt(i) > 0)
            fireTemplate.setFireRateRoundsPerMinuteAt(i, original);
    }
    for (std::size_t c = 0; c < weapon.changes.size(); ++c)
    {
        const Change& change = weapon.changes[c];
        if (change.target == openbf2_channel::kFireRateTargetAll)
        {
            fireTemplate.setRoundsPerMinute(change.roundsPerMinute);
            for (int i = 0; i < count; ++i)
                if (fireTemplate.getFireRateRoundsPerMinuteAt(i) > 0)
                    fireTemplate.setFireRateRoundsPerMinuteAt(i, 0);
        }
        else if (change.target & openbf2_channel::kFireRateTargetEntry)
        {
            fireTemplate.setFireRateRoundsPerMinuteAt(change.target & 0x7F, change.roundsPerMinute);
        }
        else
        {
            const std::vector<FireRate>& rates = fireTemplate.getFireRates();
            for (int i = 0; i < count; ++i)
                if (static_cast<int>(rates[i]) == change.target)
                    fireTemplate.setFireRateRoundsPerMinuteAt(i, change.roundsPerMinute);
        }
    }
}

void restore(FireCompTemplate& fireTemplate, const WeaponChanges& weapon)
{
    WeaponChanges original(weapon);
    original.changes.clear();
    replay(fireTemplate, original);
}

std::string describeTarget(unsigned char target)
{
    if (target == openbf2_channel::kFireRateTargetAll)
        return "all";
    if (target & openbf2_channel::kFireRateTargetEntry)
        return format("entry %d", (target & 0x7F) + 1);
    return modeName(target);
}

// "single 450 | auto 450 | auto 650", the selected entry in brackets.
std::string describeList(const FireCompTemplate& fireTemplate, int selected)
{
    std::string out;
    const std::vector<FireRate>& rates = fireTemplate.getFireRates();
    for (int i = 0; i < entryCount(fireTemplate); ++i)
    {
        if (!out.empty())
            out += " | ";
        const std::string entry = format("%s %d", modeName(static_cast<int>(rates[i])),
                                         fireTemplate.getEffectiveRoundsPerMinute(i));
        out += i == selected ? "[" + entry + "]" : entry;
    }
    if (out.empty())
        out = format("(no list) %d", fireTemplate.getRoundsPerMinute());
    return out;
}

// Parses the console target. Returns false with a message for a bad value.
bool parseTarget(const std::string& text, const FireCompTemplate& fireTemplate, unsigned char& target,
                 std::string& error)
{
    const std::string lower = lowerCase(text);
    if (lower.empty() || lower == "all")
    {
        target = openbf2_channel::kFireRateTargetAll;
        return true;
    }
    int mode = -1;
    if (lower == "single")
        mode = 0;
    else if (lower == "burst")
        mode = 1;
    else if (lower == "auto")
        mode = 2;
    const std::vector<FireRate>& rates = fireTemplate.getFireRates();
    if (mode >= 0)
    {
        for (std::size_t i = 0; i < rates.size(); ++i)
            if (static_cast<int>(rates[i]) == mode)
            {
                target = static_cast<unsigned char>(mode);
                return true;
            }
        error = format("the weapon has no %s mode", modeName(mode));
        return false;
    }
    char* end = 0;
    const long position = std::strtol(lower.c_str(), &end, 10);
    if (end && *end == 0 && position >= 1 && position <= static_cast<long>(rates.size()) && position <= 0x7F)
    {
        target = static_cast<unsigned char>(openbf2_channel::kFireRateTargetEntry | (position - 1));
        return true;
    }
    error = format("target must be all, single, burst, auto or 1-%d", static_cast<int>(rates.size()));
    return false;
}

// Adds a change and applies it to the live template. Both sides.
void addChange(const std::string& name, FireCompTemplate& fireTemplate, unsigned char target, int roundsPerMinute)
{
    const std::string key = lowerCase(name);
    ChangeMap::iterator it = changes().find(key);
    if (it == changes().end())
    {
        WeaponChanges weapon;
        weapon.name = name;
        weapon.originalRoundsPerMinute = fireTemplate.getRoundsPerMinute();
        for (int i = 0; i < entryCount(fireTemplate); ++i)
            weapon.originalEntries.push_back(fireTemplate.getFireRateRoundsPerMinuteAt(i));
        it = changes().insert(std::make_pair(key, weapon)).first;
    }
    Change change;
    change.target = target;
    change.roundsPerMinute = roundsPerMinute;
    it->second.changes.push_back(change);
    replay(fireTemplate, it->second);
    event("set weapon=%s target=%s rpm=%d list=%s", name.c_str(), describeTarget(target).c_str(),
          roundsPerMinute, describeList(fireTemplate, -1).c_str());
}

// Removes one weapon's changes and restores its live template. False when it had none.
bool resetWeapon(const std::string& name)
{
    ChangeMap::iterator it = changes().find(lowerCase(name));
    if (it == changes().end())
        return false;
    FireCompTemplate* const fireTemplate = findFireTemplate(it->second.name);
    if (fireTemplate)
        restore(*fireTemplate, it->second);
    event("reset weapon=%s live=%d", it->second.name.c_str(), fireTemplate ? 1 : 0);
    changes().erase(it);
    return true;
}

int resetAll()
{
    int count = 0;
    while (!changes().empty())
    {
        const std::string name = changes().begin()->second.name;
        if (!resetWeapon(name))
            changes().erase(changes().begin());
        ++count;
    }
    return count;
}

// ---- Server messages ----

void sendSet(int connectionId, const std::string& name, unsigned char target, int roundsPerMinute)
{
    openbf2_channel::FireRateSetMessage message;
    std::memset(&message, 0, sizeof(message));
    message.version = openbf2_channel::kFireRateSetVersion;
    message.target = target;
    message.roundsPerMinute = static_cast<unsigned int>(roundsPerMinute > 0 ? roundsPerMinute : 0);
    std::strncpy(message.weapon, name.c_str(), sizeof(message.weapon) - 1);
    openbf2_channel::serverSendExtension(connectionId, openbf2_channel::CAP_FIRERATE_SET,
                                         openbf2_channel::MSG_FIRERATE_SET, &message, sizeof(message));
}

// ---- openbf2.stats.fireRate ----

struct Stream
{
    Stream() : component(0), entry(-1), roundsPerMinute(0), firstTick(0), lastTick(0), completeTick(0), rounds(0) {}
    const FireComp* component;
    std::string     weapon;
    int             entry;
    int             roundsPerMinute;
    unsigned int    firstTick, lastTick, completeTick, rounds;
    std::chrono::steady_clock::time_point firstTime, lastTime;
};

struct Stats
{
    Stats() : overlay(false) {}
    bool   overlay;
    Stream now;
    Stream last;     // the previous stream of at least 3 rounds
};

Stats& stats()
{
    static Stats value;
    return value;
}

std::string describeStream(const char* label, const Stream& stream)
{
    if (stream.rounds < 2 || stream.lastTick <= stream.firstTick)
        return format("%s  %u rounds", label, stream.rounds);
    const double tickRate = static_cast<double>((stream.rounds - 1) * world::exactFireRateTicksPerMinute())
        / static_cast<double>(stream.lastTick - stream.firstTick);
    const double seconds = std::chrono::duration<double>(stream.lastTime - stream.firstTime).count();
    const double wallRate = seconds > 0.0 ? static_cast<double>(stream.rounds - 1) * 60.0 / seconds : 0.0;
    return format("%s  %u rounds  set %d  ticks %.0f rpm  wall %.0f rpm", label, stream.rounds,
                  stream.roundsPerMinute, tickRate, wallRate);
}

// The local player's held fire component, or null.
FireComp* localFireComp()
{
#if DEDICATED
    return 0;
#else
    if (!world::playerManager)
        return 0;
    world::IPlayer* const player = world::playerManager->getLocalHumanPlayer();
    if (!player)
        return 0;
    world::IPlayerControlObject* const vehicle = static_cast<Player*>(player)->getWeaponVehicle();
    if (!vehicle)
        return 0;
    for (int i = 0; i <= 2; ++i)
    {
        world::IObject* const weapon = vehicle->getActiveWeapon(i);
        if (!weapon || !weapon->queryInterface(world::IID_IWeaponObject))
            continue;
        world::IWeaponFireComp* const fire =
            static_cast<world::GenericFireArm*>(weapon)->getFireCompForRealShot();
        if (fire)
            return static_cast<FireComp*>(fire);
    }
    return 0;
#endif
}

bool isLocalPlayers(const FireComp& component)
{
#if DEDICATED
    (void)component;
    return false;
#else
    world::GenericFireArm* const firearm = component.ownerFireArm();
    return firearm && world::playerManager && firearm->getPlayer()
        && firearm->getPlayer() == world::playerManager->getLocalHumanPlayer();
#endif
}

} // namespace

// ---- Server ----

std::string serverSetCommand(std::string weapon, int roundsPerMinute, std::string target)
{
    if (!isServerProcess())
        return "openbf2.sv.fireRate: only the server (or a listen host) can change fire rates";
    if (roundsPerMinute < kMinRoundsPerMinute || roundsPerMinute > kMaxRoundsPerMinute)
        return format("openbf2.sv.fireRate: rpm must be %d-%d", kMinRoundsPerMinute, kMaxRoundsPerMinute);
    if (weapon.size() >= static_cast<std::string::size_type>(openbf2_channel::kFireRateWeaponName))
        return "openbf2.sv.fireRate: weapon name too long";
    FireCompTemplate* const fireTemplate = findFireTemplate(weapon);
    if (!fireTemplate)
        return "openbf2.sv.fireRate: no weapon template with a fire component named " + weapon;
    unsigned char code = 0;
    std::string error;
    if (!parseTarget(target, *fireTemplate, code, error))
        return "openbf2.sv.fireRate: " + error;
    addChange(weapon, *fireTemplate, code, roundsPerMinute);
    sendSet(-1, weapon, code, roundsPerMinute);
    return format("%s %s -> %d rpm. Now: %s", weapon.c_str(), describeTarget(code).c_str(), roundsPerMinute,
                  describeList(*fireTemplate, -1).c_str());
}

std::string serverResetCommand(std::string weapon)
{
    if (!isServerProcess())
        return "openbf2.sv.fireRateReset: only the server (or a listen host) can change fire rates";
    if (weapon.empty() || lowerCase(weapon) == "all")
    {
        const int count = resetAll();
        sendSet(-1, std::string(), openbf2_channel::kFireRateTargetResetAll, 0);
        return format("fire rates reset (%d weapons)", count);
    }
    if (!resetWeapon(weapon))
        return "openbf2.sv.fireRateReset: no change for " + weapon;
    sendSet(-1, weapon, openbf2_channel::kFireRateTargetReset, 0);
    return weapon + " reset";
}

void serverSendAll(int connectionId)
{
    sendSet(connectionId, std::string(), openbf2_channel::kFireRateTargetResetAll, 0);
    for (ChangeMap::const_iterator it = changes().begin(); it != changes().end(); ++it)
        for (std::size_t c = 0; c < it->second.changes.size(); ++c)
            sendSet(connectionId, it->second.name, it->second.changes[c].target,
                    it->second.changes[c].roundsPerMinute);
    if (!changes().empty())
        event("welcome sent connection=%d weapons=%d", connectionId, static_cast<int>(changes().size()));
}

// ---- Both sides ----

std::string infoCommand(std::string weapon)
{
    FireCompTemplate* const fireTemplate = findFireTemplate(weapon);
    if (!fireTemplate)
        return "openbf2.fireRateInfo: no weapon template with a fire component named " + weapon;
    ChangeMap::const_iterator it = changes().find(lowerCase(weapon));
    if (it != changes().end())
        replay(*fireTemplate, it->second);
    std::string out = format("%s: roundsPerMinute %d, list %s", weapon.c_str(), fireTemplate->getRoundsPerMinute(),
                             describeList(*fireTemplate, -1).c_str());
    if (it == changes().end())
        return out + ", no live change";
    out += ", changes:";
    for (std::size_t c = 0; c < it->second.changes.size(); ++c)
        out += format(" %s=%d", describeTarget(it->second.changes[c].target).c_str(),
                      it->second.changes[c].roundsPerMinute);
    return out;
}

void refresh(const FireComp& component)
{
    if (changes().empty())
        return;
    const std::string name = weaponName(component);
    if (name.empty())
        return;
    ChangeMap::const_iterator it = changes().find(lowerCase(name));
    if (it == changes().end())
        return;
    FireCompTemplate* const fireTemplate = const_cast<FireCompTemplate*>(component.fireCompTemplate());
    if (!fireTemplate)
        return;
    const int before = fireTemplate->getEffectiveRoundsPerMinute(component.getFireRateIndex());
    replay(*fireTemplate, it->second);
    const int after = fireTemplate->getEffectiveRoundsPerMinute(component.getFireRateIndex());
    if (before != after)
        event("refresh weapon=%s entry=%d rpm %d -> %d (template loaded again)", name.c_str(),
              component.getFireRateIndex() + 1, before, after);
}

void noteLocalSwitch(const FireComp& component)
{
    const FireCompTemplate* const fireTemplate = component.fireCompTemplate();
    if (!fireTemplate)
        return;
    const std::string name = weaponName(component);
    world::GenericFireArm* const firearm = component.ownerFireArm();
    world::IPlayer* const player = firearm ? firearm->getPlayer() : 0;
    const int playerId = player ? player->getId() : -1;
    const bool duplicates = fireTemplate->hasDuplicateFireRates();
    event("switch weapon=%s player=%d mode=%s entry=%d/%d rpm=%d duplicates=%d", name.c_str(), playerId,
          modeName(static_cast<int>(component.getFireRate())), component.getFireRateIndex() + 1,
          entryCount(*fireTemplate), fireTemplate->getEffectiveRoundsPerMinute(component.getFireRateIndex()),
          duplicates ? 1 : 0);
    if (!duplicates || !isServerProcess() || playerId < 0 || playerId > 0xFFFF || !firearm->getTemplate())
        return;
    openbf2_channel::FireRateModeMessage message;
    message.version = openbf2_channel::kFireRateModeVersion;
    message.entry = static_cast<unsigned char>(component.getFireRateIndex());
    message.playerId = static_cast<unsigned short>(playerId);
    message.weaponTemplateId = firearm->getTemplate()->getId();
    openbf2_channel::serverSendExtension(-1, openbf2_channel::CAP_FIRERATE_MODE, openbf2_channel::MSG_FIRERATE_MODE,
                                         &message, sizeof(message), playerId);
    event("mode sent weapon=%s player=%d entry=%d", name.c_str(), playerId, component.getFireRateIndex() + 1);
}

void noteShot(const FireComp& component, unsigned int fireTick, unsigned int completeTick)
{
    Stats& s = stats();
    if (!s.overlay || !isLocalPlayers(component))
        return;
    const int entry = component.getFireRateIndex();
    const int roundsPerMinute = component.currentRoundsPerMinute();
    const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
    Stream& stream = s.now;
    const bool continued = stream.component == &component && stream.entry == entry
        && stream.roundsPerMinute == roundsPerMinute && fireTick >= stream.lastTick
        && fireTick <= stream.completeTick + world::ExactFireRateSchedule::kCatchUpTicks;
    if (!continued)
    {
        if (stream.rounds >= 3)
            s.last = stream;
        stream = Stream();
        stream.component = &component;
        stream.weapon = weaponName(component);
        stream.entry = entry;
        stream.roundsPerMinute = roundsPerMinute;
        stream.firstTick = fireTick;
        stream.firstTime = now;
    }
    stream.lastTick = fireTick;
    stream.completeTick = completeTick;
    stream.lastTime = now;
    ++stream.rounds;
}

// ---- Client ----

void clientHandleSet(const void* payload)
{
    if (!payload || isServerProcess())
        return;                                       // a listen host applied the server's list itself
    openbf2_channel::FireRateSetMessage message;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != openbf2_channel::kFireRateSetVersion)
        return;                                       // unknown layout: ignored
    message.weapon[sizeof(message.weapon) - 1] = 0;
    const std::string name(message.weapon);
    if (message.target == openbf2_channel::kFireRateTargetResetAll)
    {
        const int count = resetAll();
        event("received reset-all weapons=%d", count);
        return;
    }
    if (message.target == openbf2_channel::kFireRateTargetReset)
    {
        resetWeapon(name);
        return;
    }
    const int roundsPerMinute = static_cast<int>(message.roundsPerMinute);
    if (roundsPerMinute < kMinRoundsPerMinute || roundsPerMinute > kMaxRoundsPerMinute)
        return;
    FireCompTemplate* const fireTemplate = findFireTemplate(name);
    if (!fireTemplate)
    {
        event("received weapon=%s target=%s rpm=%d: no such template here", name.c_str(),
              describeTarget(message.target).c_str(), roundsPerMinute);
        return;
    }
    if ((message.target & openbf2_channel::kFireRateTargetEntry) && message.target != openbf2_channel::kFireRateTargetAll
        && (message.target & 0x7F) >= entryCount(*fireTemplate))
        return;
    if (!(message.target & openbf2_channel::kFireRateTargetEntry) && message.target > 2)
        return;
    addChange(name, *fireTemplate, message.target, roundsPerMinute);
}

void clientHandleMode(const void* payload)
{
#if DEDICATED
    (void)payload;
#else
    if (!payload || isServerProcess() || !world::playerManager)
        return;
    openbf2_channel::FireRateModeMessage message;
    std::memcpy(&message, payload, sizeof(message));
    if (message.version != openbf2_channel::kFireRateModeVersion)
        return;
    world::IPlayer* const player = world::playerManager->getPlayerFromId(message.playerId);
    if (!player || player == world::playerManager->getLocalHumanPlayer())
        return;
    world::IPlayerControlObject* const vehicle = static_cast<Player*>(player)->getWeaponVehicle();
    if (!vehicle)
        return;
    for (int i = 0; i <= 2; ++i)
    {
        world::IObject* const weapon = vehicle->getActiveWeapon(i);
        if (!weapon || !weapon->getTemplate() || weapon->getTemplate()->getId() != message.weaponTemplateId
            || !weapon->queryInterface(world::IID_IWeaponObject))
            continue;
        world::IWeaponFireComp* const fire = static_cast<world::GenericFireArm*>(weapon)->getFireCompForRealShot();
        if (!fire)
            continue;
        FireComp* const component = static_cast<FireComp*>(fire);
        component->setFireRateIndex(message.entry);
        event("mode received weapon=%s player=%d entry=%d now=%d", weapon->getTemplate()->getName().c_str(),
              static_cast<int>(message.playerId), message.entry + 1, component->getFireRateIndex() + 1);
        return;
    }
    event("mode received player=%d entry=%d: weapon not held", static_cast<int>(message.playerId),
          message.entry + 1);
#endif
}

void clientReset()
{
    if (isServerProcess() || changes().empty())
        return;
    const int count = resetAll();
    event("left server, restored weapons=%d", count);
}

bool statsOverlay()
{
    return stats().overlay;
}

void setStatsOverlay(bool on)
{
    stats().overlay = on;
    if (!on)
    {
        stats().now = Stream();
        stats().last = Stream();
    }
}

void collectStatsLines(std::vector<std::string>& out, bool evenIfOff)
{
    Stats& s = stats();
    if (!s.overlay && !evenIfOff)
        return;
    out.push_back("fire rate");
    const FireComp* const component = localFireComp();
    const FireCompTemplate* const fireTemplate = component ? component->fireCompTemplate() : 0;
    if (!component || !fireTemplate)
    {
        out.push_back("weapon  none");
    }
    else
    {
        const int entry = component->getFireRateIndex();
        const int roundsPerMinute = component->currentRoundsPerMinute();
        const std::string name = weaponName(*component);
        const bool changed = changes().find(lowerCase(name)) != changes().end();
        out.push_back("weapon  " + name);
        out.push_back(format("mode  %s  entry %d/%d%s", modeName(static_cast<int>(component->getFireRate())),
                             entry + 1, entryCount(*fireTemplate), fireTemplate->hasDuplicateFireRates()
                                 ? "  (position switching)" : ""));
        out.push_back("list  " + describeList(*fireTemplate, entry));
        out.push_back(format("set  %d rpm  from %s", roundsPerMinute,
                             changed ? "openbf2.sv.fireRate"
                                     : (fireTemplate->getFireRateRoundsPerMinuteAt(entry) > 0
                                            ? "fireRateRoundsPerMinute" : "roundsPerMinute")));
        const int ticksPerMinute = world::exactFireRateTicksPerMinute();
        if (roundsPerMinute > 0)
            out.push_back(format("ideal  %.2f ticks/round at %d Hz  %.1f ms  retail %d rpm",
                                 static_cast<double>(ticksPerMinute) / roundsPerMinute, ticksPerMinute / 60,
                                 60000.0 / roundsPerMinute,
                                 ticksPerMinute / (ticksPerMinute / roundsPerMinute > 0
                                                       ? ticksPerMinute / roundsPerMinute : 1)));
    }
    if (s.now.rounds > 0)
        out.push_back(describeStream("now", s.now));
    if (s.last.rounds > 0)
        out.push_back(describeStream("last", s.last));
}

} // namespace firerateoverrides
} // namespace hfe
} // namespace dice
