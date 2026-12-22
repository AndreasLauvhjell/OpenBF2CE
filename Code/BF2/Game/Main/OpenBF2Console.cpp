// [CHOSEN, not recovered] The `openbf2.*` console object. This is an OpenBF2 extension, not a
// recovered Battlefield 2 1.50 command; no retail image defines it. `openbf2.addModDll <name>` loads
// a native module at run time - a mod, or an integration shim such as bf2hub. <name> is a module base
// name, normally WITHOUT an extension (e.g. `bf2hub`); this binding appends the platform's library
// extension - .dll on Windows, .so on ELF - so one config line works on every build.
// Issue: B2BF/OpenBF2#39 (approach discussed there before implementation).
//
// Where it is driven from: the dedicated server runs an optional `openbf2.con` from the active mod
// directory before Python initialization (GameServer::init), so an addModDll line there takes effect
// before the Python host comes up. It is equally callable from ServerSettings.con, Init.con, rcon,
// Python, or the server console.
//
// Safety model (discussed in the issue):
//   - Dedicated-server image only. The loader compiles out of the client and editor, so a
//     downloaded map cannot reach it on a player's machine.
//   - It loads native code, so it is meant for operator-controlled config only: the active mod's
//     loose openbf2.con, ServerSettings.con, Init.con, rcon, Python, or the server console. Do not
//     expose it to untrusted content.
//
// Loader contract (lenient, so both plugin styles work):
//   - A module exporting initDll(IClassManager*) is initialised through the same handshake the
//     engine uses for its own plugins (Core/PluginDll.cpp); a false return unloads it and fails.
//   - A module without initDll is kept loaded, because its DllMain has already run. That is what a
//     DllMain-based integration such as bf2hub needs: its DllMain (server path, gated on the host
//     image name containing "w32ded") patches the engine's dice_py import slots Py_InitModule4 and
//     PyImport_ImportModule, so bf2hublib and bf2.bf2hub are injected when the engine registers its
//     `host` module and imports `bf2`. This is why openbf2.con runs before Python init - load it
//     afterward and the hooks are too late.
//   - This loader does not itself reroute sockets. bf2hub's GameSpy/master redirection relied on an
//     install-time patch of the host's import table that a runtime load does not reproduce; the
//     online services' addresses are selected on the command line with +onlineProviderConfig
//     (Game/MatchMaking/OnlineProvider.h), never by a console command.
//
// Client image: the same object carries OpenBF2's client-only diagnostic overlays (see the client
// block at the end of this file). They show only local figures and change no game state.

#include "../../Core/PerfLog003Switch.h"   // [TEMP] openbf2.debug.perfLog
#include "../../Core/PerfData003Switch.h"  // [TEMP] openbf2.debug.perfData, openbf2.sv.debug.perfData
#include "../../Core/ConsoleObjectMacro.h"
#include <cstdlib>
#include "ClientNetSettings.h"          // [CHOSEN, not recovered] openbf2.effects.*
#include "../../Core/BotSkillSettings.h"   // [CHOSEN, not recovered] openbf2.sv.bot.*
#include "../../Core/TickWindowSettings.h"   // [CHOSEN, not recovered] openbf2.sv.tickrate.fixes
#include "../../Core/VehicleAbilitySettings.h"   // [CHOSEN, not recovered] openbf2.sv.vehicleAbility.*
#include "../../Core/PerfCache.h"   // openbf2.perf.cache.*
#include "../../Core/Mt/MtSwitches.h"   // openbf2.mt.*
#include "../../Core/RagdollStepSettings.h"       // [CHOSEN, not recovered] openbf2.ragdoll.stepCap
#include "../../Core/ReplayBundleSettings.h"       // [CHOSEN, not recovered] openbf2.replay.skipUnnetworked
#include "../GameServer/KillfeedPolicy.h"   // [CHOSEN, not recovered] openbf2.sv.killfeed.*
#include "../GameServer/ParachuteSettings.h" // [CHOSEN, not recovered] openbf2.sv.parachute.*
#include "../Common/Suppression.h"          // [CHOSEN, not recovered] openbf2.sv.suppression.fillScale
#include "KillfeedSettings.h"           // [CHOSEN, not recovered] openbf2.hud.killfeed*
#include "RadioVolumeSettings.h"      // [CHOSEN, not recovered] openbf2.audio.radioVolume
#include "../GameLogic/AdminThirdPerson.h"   // [CHOSEN, not recovered] openbf2.sv.adminThirdPerson / openbf2.thirdperson
#include "../GameLogic/AdminFreeCamera.h"   // [CHOSEN, not recovered] openbf2.sv.adminFreecam / openbf2.freecam
#include "../GameServer/GunnerSpawnProtection.h" // [CHOSEN, not recovered] openbf2.sv.gunner.spawnprotection
#include "../GameServer/GunnerSeatChainFix.h"    // [CHOSEN, not recovered] openbf2.sv.gunner.seatchainfix
#include "../../Core/TempLog.h"   // [TEMP] openbf2.debug.log
#include "../../Animation/BoneAnimation/RagDollSettings.h"   // [CHOSEN, not recovered] openbf2.ragdoll.*
#include "../Common/OpenBF2Channel.h"    // serverRagdollSettingsChanged
#include "../../Menu/GrenadeSpotSettings.h"   // [CHOSEN, not recovered] openbf2.spot.grenadeRange
#include "../Objects/CalloutSettings.h"         // [CHOSEN, not recovered] openbf2.callout.*
#include "FrameCapSettings.h"        // [CHOSEN, not recovered] openbf2.game.frameCapMin
#include "../GameServer/PlayerNameSettings.h"   // [CHOSEN, not recovered] openbf2.sv.maxPlayerNameLength

namespace dice {
namespace hfe {
namespace {

// [CHOSEN, not recovered] Setter of one openbf2(.sv).ragdoll.* switch. A server (also a listen
// server) passes the change on to its OpenBF2 clients.
template <::dice::anim::ragdoll_settings::Switch S>
void openBf2SetRagdoll(bool on)
{
    ::dice::anim::ragdoll_settings::setLocal(S, on);
    openbf2_channel::serverRagdollSettingsChanged();
}

} // anonymous namespace
} // namespace hfe
} // namespace dice

#if DEDICATED

// All STL and engine headers are included before <windows.h> so its min/max macros cannot break them.
#include "../../IO/Console/Console.h"
#include "../GameLogic/AdminThirdPerson.h"            // openbf2.sv.adminThirdPerson
#include "../GameLogic/AdminNames.h"                  // openbf2.sv.admins
#include "../GameServer/ServerSettings.h"   // player_limits - openbf2.sv.maxPlayersLimit; start_gate - openbf2.sv.numPlayersNeededToStartOverride
#include "../GameServer/CovertReloadPolicy.h"   // [CHOSEN, not recovered] openbf2.sv.covertreloadshout*
#include "StatusWindowSettings.h"           // [CHOSEN, not recovered] openbf2.sv.statusWindow.*

#include <string>
#include <vector>
#include <cstdio>
#include <cstring>

#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <dlfcn.h>
#endif

namespace dice {
namespace hfe {

class ClassManager;
extern ClassManager* classManager;   // Core/Globals.cpp - the host singleton handed to a plugin initDll.

namespace {

const char* const kOpenBf2ConsoleTag = "openbf2.console";

// Matches the initDll signature Core/PluginDll.cpp loads for engine plugins.
typedef bool (__cdecl* InitDllFn)(void*);

struct LoadedModule
{
    std::string requested;   // the name exactly as typed in the console
    std::string resolved;    // the platform path actually handed to the loader
    void*       handle;
};

// Function-local so it is constructed before any binding's static constructor runs and never
// becomes a load-order problem. It exists only to dedupe repeat loads and keep handles alive.
std::vector<LoadedModule>& loadedModules()
{
    static std::vector<LoadedModule> modules;
    return modules;
}

// Case-insensitive suffix test. Used only to avoid doubling an extension the operator already typed.
bool endsWithNoCase(const std::string& s, const char* suffix)
{
    const std::size_t n = std::strlen(suffix);
    if (s.size() < n)
        return false;
    for (std::size_t i = 0; i < n; ++i)
    {
        char a = s[s.size() - n + i];
        char b = suffix[i];
        if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
        if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
        if (a != b)
            return false;
    }
    return true;
}

// Resolves the console argument - a module base name, normally WITHOUT extension (e.g. "bf2hub") -
// to the platform's library file(s) to try, in order. The platform extension is appended here, so a
// single openbf2.con line (openbf2.addModDll bf2hub) works on every build: .dll on Windows, .so on
// ELF. A name that already carries a path separator is taken as given (an explicit operator path),
// and an extension the operator already typed is not doubled. On ELF both lib<name>.so and <name>.so
// are tried - the engine's lib-prefixed plugin convention and a bare .so. Case is preserved
// (filenames are case-sensitive on ELF, so the name must match the file there).
std::vector<std::string> resolveModuleCandidates(const std::string& name)
{
    std::vector<std::string> out;
#if defined(_WIN32)
    if (name.find('/') != std::string::npos || name.find('\\') != std::string::npos)
    {
        out.push_back(name);                            // explicit path, used verbatim
        return out;
    }
    std::string file = name;
    if (!endsWithNoCase(file, ".dll"))
        file += ".dll";
    out.push_back(std::string(".\\") + file);           // from the current directory, not the system DLL search path
#else
    if (name.find('/') != std::string::npos)
    {
        out.push_back(name);
        return out;
    }
    // [CHOSEN, not recovered] macOS uses .dylib for the same lib<name> convention; a typed .so or
    // .dll is still stripped so one config line keeps working on every build.
#if defined(__APPLE__)
    const char* const suffix = ".dylib";
#else
    const char* const suffix = ".so";
#endif
    std::string base = name;
    if (endsWithNoCase(base, ".so"))
        base.erase(base.size() - 3);
#if defined(__APPLE__)
    else if (endsWithNoCase(base, ".dylib"))
        base.erase(base.size() - 6);
#endif
    else if (endsWithNoCase(base, ".dll"))
        base.erase(base.size() - 4);
    const std::string stem = (base.compare(0, 3, "lib") == 0) ? base.substr(3) : base;
    out.push_back(std::string("lib") + stem + suffix);
    if (base != std::string("lib") + stem)              // skip the duplicate when the name already had lib
        out.push_back(base + suffix);
#endif
    return out;
}

std::string lastOsError()
{
#if defined(_WIN32)
    char buf[32];
    std::sprintf(buf, "error %lu", static_cast<unsigned long>(::GetLastError()));
    return std::string(buf);
#else
    const char* msg = ::dlerror();
    return msg ? std::string(msg) : std::string("unknown error");
#endif
}

void* openModule(const std::string& path)
{
#if defined(_WIN32)
    return ::LoadLibraryA(path.c_str());
#else
    return ::dlopen(path.c_str(), RTLD_LAZY);
#endif
}

void closeModule(void* handle)
{
#if defined(_WIN32)
    ::FreeLibrary(static_cast<HMODULE>(handle));
#else
    ::dlclose(handle);
#endif
}

void* moduleSymbol(void* handle, const char* symbol)
{
#if defined(_WIN32)
    return reinterpret_cast<void*>(::GetProcAddress(static_cast<HMODULE>(handle), symbol));
#else
    return ::dlsym(handle, symbol);
#endif
}

// Loads the named module. Returns a human-readable status string (empty is never returned, so the
// outcome always reaches an operator over rcon or the server console). Also echoed to the server
// console so the result is visible when a script discards the return value.
std::string openBf2AddModDll(const std::string& name)
{
    std::string result;

    if (name.empty())
    {
        result = "openbf2.addModDll: no module name given";
    }
    else
    {
        std::vector<LoadedModule>& mods = loadedModules();
        bool already = false;
        for (std::vector<LoadedModule>::const_iterator it = mods.begin(); it != mods.end(); ++it)
        {
            if (it->requested == name)
            {
                already = true;
                break;
            }
        }

        if (already)
        {
            result = "openbf2.addModDll: '" + name + "' already loaded";
        }
        else
        {
            const std::vector<std::string> candidates = resolveModuleCandidates(name);
            void* handle = 0;
            std::string resolved;
            std::string tried;
            std::string lastErr;
            for (std::vector<std::string>::const_iterator c = candidates.begin();
                 c != candidates.end(); ++c)
            {
                if (!tried.empty())
                    tried += ", ";
                tried += *c;
                handle = openModule(*c);
                if (handle)
                {
                    resolved = *c;
                    break;
                }
                lastErr = lastOsError();
            }

            if (!handle)
            {
                result = "openbf2.addModDll: could not load '" + name + "' (tried " + tried
                         + "; last error: " + lastErr + ")";
            }
            else
            {
                InitDllFn initDll = reinterpret_cast<InitDllFn>(moduleSymbol(handle, "initDll"));
                if (initDll && !initDll(reinterpret_cast<void*>(classManager)))
                {
                    closeModule(handle);
                    result = "openbf2.addModDll: initDll refused '" + resolved + "'";
                }
                else
                {
                    LoadedModule entry;
                    entry.requested = name;
                    entry.resolved  = resolved;
                    entry.handle    = handle;
                    mods.push_back(entry);
                    result = std::string("openbf2.addModDll: loaded '") + resolved + "'"
                             + (initDll ? " (initDll ok)" : " (no initDll; DllMain only)");
                }
            }
        }
    }

    if (io::mainConsole)
        io::mainConsole->output(result);
    return result;
}

// [CHOSEN, not recovered] openbf2.sv.maxPlayersLimit: the ceiling for sv.maxPlayers and map-list
// sizes (Game/GameServer/ServerSettings.h, player_limits). Set it in ServerSettings.con (any line;
// sv.maxPlayers is re-applied). Not in openbf2.con: the map list loads before that file runs, so its
// sizes would stay clamped to the old ceiling.
void openBf2SetMaxPlayersLimit(int limit)
{
    const std::string status = player_limits::setMaxPlayersLimit(limit);
    if (io::mainConsole)
        io::mainConsole->output(status);
    std::fprintf(stderr, "[openbf2] %s\n", status.c_str());   // also in the start log
    std::fflush(stderr);
}

// [CHOSEN, not recovered] openbf2.sv.squadCount (9..15, retail 9) and openbf2.sv.squadSize
// (6..15, retail 6), see player_limits in ServerSettings.h. The squad count is read when the
// server builds its squads at the first map load, so set it in ServerSettings.con. Squads above 9
// need the OpenBF2 client; squad sizes above 6 also work for retail clients.
void reportPlayerLimitStatus(const std::string& status)
{
    if (io::mainConsole)
        io::mainConsole->output(status);
    std::fprintf(stderr, "[openbf2] %s\n", status.c_str());
    std::fflush(stderr);
}

void openBf2SetSquadCount(int count)
{
    reportPlayerLimitStatus(player_limits::setSquadCount(count));
}

void openBf2SetSquadSize(int size)
{
    reportPlayerLimitStatus(player_limits::setSquadSize(size));
}

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_METHOD_1_RET_ACTIVE(addModDll, openBf2AddModDll, std::string, true,
                                std::string, kOpenBf2ConsoleTag)
// [CHOSEN, not recovered] openbf2.ragdoll.stepCap (Core/RagdollStepSettings.h): 1 = the ragdoll step is never shorter than 1/120 s
// (240 and 480 Hz run it as 120 Hz), 0 = one step per tick at every rate. Client and server (default 1).
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.stepCap", bool, true, ragdoll_step_settings::cap(),
                              ragdoll_step_settings::setCap, kOpenBf2ConsoleTag)
// [CHOSEN, not recovered] openbf2.replay.skipUnnetworked (Core/ReplayBundleSettings.h): 1 = above 120 Hz a bundle without a network component
// (camera mounts) is not stepped again in prediction replays, 0 = scaled replay at every rate. Client (default 1).
BF2_CONSOLE_PROPERTY_FN_NAMED("replay.skipUnnetworked", bool, true, replay_bundle_settings::skipUnnetworked(),
                              replay_bundle_settings::setSkipUnnetworked, kOpenBf2ConsoleTag)

// [CHOSEN, not recovered] openbf2.sv.vehicleAbility.tickScale (Core/VehicleAbilitySettings.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.vehicleAbility.tickScale", bool, true, ::dice::hfe::vehicle_ability_settings::tickScale(),
                              ::dice::hfe::vehicle_ability_settings::setTickScale, kOpenBf2ConsoleTag)
// [CHOSEN, not recovered] openbf2.sv.admins "Name1;Name2": the shared admin list (AdminNames.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.admins", std::string, true, admin_names::sharedList(),
                              admin_names::setSharedList, kOpenBf2ConsoleTag)
// [CHOSEN, not recovered] openbf2.sv.adminThirdPerson "Name1;Name2": who may use the camera keys on foot.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.adminThirdPerson", std::string, true,
                              admin_third_person::adminList(),
                              admin_third_person::setAdminList, kOpenBf2ConsoleTag)

// [CHOSEN, not recovered] openbf2.sv.bot.* (Core/BotSkillSettings.h): 1 = follows the tick rate, 0 = 30 Hz level.
// how often bots think, plan and sense (default 1)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.bot.decisionsFollowTickrate", bool, true, bot_skill_settings::decisionsFollow(),
                              bot_skill_settings::setDecisionsFollow, kOpenBf2ConsoleTag)

// turn speed of the bot aim (default 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.bot.lookTurnFollowsTickrate", bool, true, bot_skill_settings::lookTurnFollows(),
                              bot_skill_settings::setLookTurnFollows, kOpenBf2ConsoleTag)

// damping of the aim controller (default 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.bot.aimDerivativeFollowsTickrate", bool, true, bot_skill_settings::aimDerivativeFollows(),
                              bot_skill_settings::setAimDerivativeFollows, kOpenBf2ConsoleTag)

// pitch average window (default 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.bot.pitchAverageFollowsTickrate", bool, true, bot_skill_settings::pitchAverageFollows(),
                              bot_skill_settings::setPitchAverageFollows, kOpenBf2ConsoleTag)

// weapon spread while a bot turns (default 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.bot.turnSpreadFollowsTickrate", bool, true, bot_skill_settings::turnSpreadFollows(),
                              bot_skill_settings::setTurnSpreadFollows, kOpenBf2ConsoleTag)

// Read-only help text for all five (a set is ignored).
static void botHelpIgnore(const std::string&) {}
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.bot.help", std::string, true, bot_skill_settings::helpText(),
                              botHelpIgnore, kOpenBf2ConsoleTag)

// [CHOSEN, not recovered] openbf2.sv.tickrate.fixes (Core/TickWindowSettings.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.tickrate.fixes", bool, true, ::dice::hfe::tick_window_settings::fixes(),
                              ::dice::hfe::tick_window_settings::setFixes, kOpenBf2ConsoleTag)
// [TEMP] openbf2.sv.debug.log 0/1: one switch for every [TEMP] test log of the dedicated server
// (Core/TempLog.h); the client has its own openbf2.debug.log. [RETIRE-WHEN: vehicle-tickrate-verified]
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.debug.log", bool, true, ::dice::hfe::templog::enabled(),
                              ::dice::hfe::templog::setEnabled, kOpenBf2ConsoleTag)
// openbf2.sv.debug.perfData 0|1 - [TEMP] the server row of the 003 performance data log (Core/PerfData003Server.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.debug.perfData", bool, true, ::dice::hfe::perfdata003::get(),
                              ::dice::hfe::perfdata003::set, kOpenBf2ConsoleTag)

// openbf2.sv.killfeed.* - [CHOSEN, not recovered] the kill feed policy the server imposes on OpenBF2
// clients (Game/GameServer/KillfeedPolicy.h): show switches, distance ranges per kind, personal lines.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.headshot.show", bool, true, killfeed_policy::killfeedPolicy().headshotShow,
                              killfeed_policy::setKillfeedHeadshotShow, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.destroyedvehicle.show", bool, true,
                              killfeed_policy::killfeedPolicy().vehicleShow,
                              killfeed_policy::setKillfeedVehicleShow, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.distance.show", bool, true, killfeed_policy::killfeedPolicy().distanceShow,
                              killfeed_policy::setKillfeedDistanceShow, kOpenBf2ConsoleTag)
// openbf2.sv.killfeed.wallbang.show / .ricochet.show <0|1> - [CHOSEN, not recovered] whether the kill distance message
// marks a bullet kill through a wall / after a ricochet (OpenBF2Channel.h kKillDistance*); 1 (default).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.wallbang.show", bool, true, killfeed_policy::killfeedPolicy().wallbangShow,
                              killfeed_policy::setKillfeedWallbangShow, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.ricochet.show", bool, true, killfeed_policy::killfeedPolicy().ricochetShow,
                              killfeed_policy::setKillfeedRicochetShow, kOpenBf2ConsoleTag)
// openbf2.sv.killfeed.vehicleexplosion.show <0|1> - [CHOSEN, not recovered] whether the server tells clients that a
// kill came from the explosion of a destroyed vehicle (MSG_KILL_EXPLOSION); 1 (default).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.vehicleexplosion.show", bool, true,
                              killfeed_policy::killfeedPolicy().vehicleExplosionShow,
                              killfeed_policy::setKillfeedVehicleExplosionShow, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.allowpersonalkillfeed", bool, true,
                              killfeed_policy::killfeedPolicy().allowPersonalKillfeed,
                              killfeed_policy::setKillfeedAllowPersonal, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.distance.minrange.headshot", int, true,
                              killfeed_policy::killfeedPolicy().minRange[0],
                              killfeed_policy::setKillfeedMinRangeHeadshot, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.distance.minrange.vehicle", int, true,
                              killfeed_policy::killfeedPolicy().minRange[1],
                              killfeed_policy::setKillfeedMinRangeVehicle, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.distance.minrange.longkill", int, true,
                              killfeed_policy::killfeedPolicy().minRange[2],
                              killfeed_policy::setKillfeedMinRangeLongkill, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.distance.maxrange.headshot", int, true,
                              killfeed_policy::killfeedPolicy().maxRange[0],
                              killfeed_policy::setKillfeedMaxRangeHeadshot, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.distance.maxrange.vehicle", int, true,
                              killfeed_policy::killfeedPolicy().maxRange[1],
                              killfeed_policy::setKillfeedMaxRangeVehicle, kOpenBf2ConsoleTag)
// openbf2.sv.maxPlayerNameLength <1-31> - [CHOSEN, not recovered] names longer than this are cut when a player is
// created or renamed. 31 (default) is the retail fix, 23 the retail value; the protocol field holds 31.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.maxPlayerNameLength", int, true,
                              player_name_settings::maxPlayerNameLength(),
                              player_name_settings::setMaxPlayerNameLength, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.distance.maxrange.longkill", int, true,
                              killfeed_policy::killfeedPolicy().maxRange[2],
                              killfeed_policy::setKillfeedMaxRangeLongkill, kOpenBf2ConsoleTag)

// [CHOSEN, not recovered] openbf2.sv.adminFreecam "Name1;Name2": players allowed the admin free
// camera (client openbf2.freecam while dead). Exact names, semicolon separated; empty = nobody.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.adminFreecam", std::string, true, admin_freecam::adminList(),
                              admin_freecam::setAdminList, kOpenBf2ConsoleTag)

// openbf2.sv.suppression.fillScale <0..5> - [CHOSEN, not recovered] how fast suppression meters fill on this
// server: every gain is multiplied by it (default 1). Server only; clients need nothing.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.suppression.fillScale", float, true, ::dice::hfe::suppression::fillScale(),
                              ::dice::hfe::suppression::setFillScale, kOpenBf2ConsoleTag)

// openbf2.sv.gunner.spawnprotection 0/1 - [CHOSEN, not recovered] spawn protection for soldiers in a
// vehicle seat (Game/GameServer/GunnerSpawnProtection.h). 1 = retail, 0 = none for seated soldiers.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.gunner.spawnprotection", bool, true,
                              ::dice::hfe::gunner_spawn_protection::enabled(),
                              ::dice::hfe::gunner_spawn_protection::setEnabled, kOpenBf2ConsoleTag)

// openbf2.sv.gunner.seatchainfix 0/1 - [CHOSEN, not recovered] live switch for the seat chain retail fix
// (Game/GameServer/GunnerSeatChainFix.h). 1 = fix on, 0 = retail. Applies from the next seat attach.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.gunner.seatchainfix", bool, true,
                              ::dice::hfe::gunner_seat_chain_fix::enabled(),
                              ::dice::hfe::gunner_seat_chain_fix::setEnabled, kOpenBf2ConsoleTag)

BF2_CONSOLE_PROPERTY_FN_NAMED("sv.maxPlayersLimit", int, true, player_limits::maxPlayersLimit(),
                              openBf2SetMaxPlayersLimit, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.squadCount", int, true, player_limits::squadCount(),
                              openBf2SetSquadCount, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.squadSize", int, true, player_limits::squadSize(),
                              openBf2SetSquadSize, kOpenBf2ConsoleTag)

// openbf2.sv.parachute.* - [CHOSEN, not recovered] canopy health (0 = off) and the death spiral chance
// in percent (Game/GameServer/ParachuteSettings.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.parachute.health", int, true, parachute_settings::canopyHealth(),
                              parachute_settings::setCanopyHealth, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.parachute.deathspinchance", int, true, parachute_settings::deathSpinChance(),
                              parachute_settings::setDeathSpinChance, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.parachute.deathanimation", int, true, parachute_settings::deathAnimation(),
                              parachute_settings::setDeathAnimation, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.parachute.stiffness", int, true, parachute_settings::stiffness(),
                              parachute_settings::setStiffness, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.parachute.joint", int, true, parachute_settings::joint(),
                              parachute_settings::setJoint, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.parachute.headhang", int, true, parachute_settings::headHang(),
                              parachute_settings::setHeadHang, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.parachute.reach", int, true, parachute_settings::reach(),
                              parachute_settings::setReach, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.parachute.armstiffness", int, true, parachute_settings::armStiffness(),
                              parachute_settings::setArmStiffness, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.parachute.legstiffness", int, true, parachute_settings::legStiffness(),
                              parachute_settings::setLegStiffness, kOpenBf2ConsoleTag)

// openbf2.sv.ragdoll.* 0/1 - [CHOSEN, not recovered] switches of the ragdoll changes
// (Animation/BoneAnimation/RagDollSettings.h): fixes = all of them, step1 = calm start, step2 = anatomy,
// then one per change. Clients that run OpenBF2 take the server's switches. Values: ragDoll.openbf2*.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.fixes", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_FIXES),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_FIXES>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.step1", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_STEP1),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_STEP1>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.step2", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_STEP2),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_STEP2>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.legNudge", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_LEG_NUDGE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_LEG_NUDGE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.deathKick", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_DEATH_KICK),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_DEATH_KICK>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.damping", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_DAMPING),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_DAMPING>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.kneeHinge", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_KNEE_HINGE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_KNEE_HINGE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.elbowLimit", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_ELBOW_LIMIT),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_ELBOW_LIMIT>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.hipLimits", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_HIP_LIMITS),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_HIP_LIMITS>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.masses", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_MASSES),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_MASSES>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.contactFriction", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_CONTACT_FRICTION),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_CONTACT_FRICTION>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.sleepFix", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_SLEEP_FIX),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_SLEEP_FIX>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.stepRescale", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_STEP_RESCALE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_STEP_RESCALE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.step3", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_STEP3),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_STEP3>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.muscle", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_MUSCLE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_MUSCLE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.neck", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_NECK),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_NECK>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.blastOnce", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_BLAST_ONCE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_BLAST_ONCE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.seatExit", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_SEAT_EXIT),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_SEAT_EXIT>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.muscleHeadOnly", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_MUSCLE_HEAD_ONLY),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_MUSCLE_HEAD_ONLY>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.speedGuard", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_SPEED_GUARD),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_SPEED_GUARD>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.birthLift", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_BIRTH_LIFT),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_BIRTH_LIFT>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.legCalm", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_LEG_CALM),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_LEG_CALM>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.birthPose", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_BIRTH_POSE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_BIRTH_POSE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.hipTight", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_HIP_TIGHT),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_HIP_TIGHT>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.legFriction", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_LEG_FRICTION),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_LEG_FRICTION>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.legRoll", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_LEG_ROLL),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_LEG_ROLL>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.worldGravity", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_WORLD_GRAVITY),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_WORLD_GRAVITY>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.settle", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_SETTLE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_SETTLE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.ownPose", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_OWN_POSE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_OWN_POSE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.poseFit", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_POSE_FIT),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_POSE_FIT>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ragdoll.shoulderLimits", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_SHOULDER_LIMITS),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_SHOULDER_LIMITS>, kOpenBf2ConsoleTag)

// [CHOSEN, not recovered] openbf2.sv.numPlayersNeededToStartOverride <n>: a start gate that level
// Init.con scripts cannot reset (-1 = off, retail). 0 lets a coop bot server start its rounds and
// cycle maps with no human connected. See start_gate in Game/GameServer/ServerSettings.h.
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.numPlayersNeededToStartOverride", int, true,
                              start_gate::numPlayersNeededToStartOverride(),
                              start_gate::setNumPlayersNeededToStartOverride, kOpenBf2ConsoleTag)
// [CHOSEN, not recovered] openbf2.sv.aiSpawnWithoutHuman 0/1: bots may take a round's first spawn
// wave without a human having spawned first (retail refuses them; 0 = retail).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.aiSpawnWithoutHuman", bool, true, start_gate::aiSpawnWithoutHuman(),
                              start_gate::setAiSpawnWithoutHuman, kOpenBf2ConsoleTag)
// openbf2.sv.covertreloadshout* - [CHOSEN, not recovered] the reload shout policy (Game/GameServer/CovertReloadPolicy.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.covertreloadshout", bool, true, covert_reload::covertReloadPolicy().enabled,
                              covert_reload::setCovertReloadShout, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.covertreloadshoutfriendlyradius", int, true,
                              covert_reload::covertReloadPolicy().friendlyRadius,
                              covert_reload::setCovertReloadRadius, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.covertreloadshoutminfriendlies", int, true,
                              covert_reload::covertReloadPolicy().minFriendlies,
                              covert_reload::setCovertReloadMinFriendlies, kOpenBf2ConsoleTag)
// openbf2.sv.ai.bot.reloadShoutMinInterval <s> - [CHOSEN, not recovered] bots only: seconds between two
// reload shouts of one bot, default 10, 0 = no extra limit (Game/GameServer/CovertReloadPolicy.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.ai.bot.reloadShoutMinInterval", int, true,
                              covert_reload::covertReloadPolicy().botMinInterval,
                              covert_reload::setBotReloadShoutMinInterval, kOpenBf2ConsoleTag)
// openbf2.sv.callout.* - [CHOSEN, not recovered] bot callout switches (Game/Objects/CalloutSettings.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.callout.reload", bool, true, callout_settings::settings().reload,
                              callout_settings::setReload, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.callout.reloadLaunchers", bool, true, callout_settings::settings().reloadLaunchers,
                              callout_settings::setReloadLaunchers, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.callout.packOnlyWhenEmpty", bool, true,
                              callout_settings::settings().packOnlyWhenEmpty,
                              callout_settings::setPackOnlyWhenEmpty, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.callout.recharging", bool, true, callout_settings::settings().recharging,
                              callout_settings::setRecharging, kOpenBf2ConsoleTag)
// [CHOSEN, not recovered] Live switches of the expanded status window (Game/Main/StatusWindowSettings.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.statusWindow.expanded", int, true,
    status_window::getExpanded(), status_window::setExpanded, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.statusWindow.fitBuffer", int, true,
    status_window::getFitBuffer(), status_window::setFitBuffer, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.statusWindow.changedRowsOnly", int, true,
    status_window::getChangedRowsOnly(), status_window::setChangedRowsOnly, kOpenBf2ConsoleTag)
// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2ConsoleObjects()
{
    return consoleBindingList(kOpenBf2ConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // DEDICATED

#if !DEDICATED

#include "../../IO/Input/MouseTickScale.h"   // [CHOSEN, not recovered] openbf2.input.spreadMouseTicks
#include "../../Core/SettingsRepostitory.h"   // openbf2.rawMouse (setting GSRawMouse)

#include "../GameClient/GameClient.h"   // the net-stat overlay mode
#include "../Common/Suppression.h"       // openbf2.suppression.*
#include "../../Menu/HudChat.h"         // the openbf2.console.* chat-history filter
#include "../../IO/Console/Console.h"   // console.clear / dump / log
#include "../../IO/Input/MouseTickScale.h"   // [CHOSEN, not recovered] input.spreadMouseTicks
#include "KillfeedCommands.h"           // openbf2.hud.killfeed.testlines / reloadlexicon
#include <cstdlib>
#include <cstdio>
#include <ctime>
#if defined(_WIN32)
#  include <direct.h>                    // _mkdir - console.dump / log
#else
#  include <sys/stat.h>                  // mkdir - console.dump / log
#endif
#include "KillfeedCommands.h"           // openbf2.hud.killfeed.testlines / reloadlexicon
#include <cstdlib>

namespace dice {
namespace hfe {

namespace {

const char* const kOpenBf2ConsoleTag = "openbf2.console";

// openbf2.audio.directChannels [CHOSEN, not recovered]: BF2Audio is a separate DLL, so the value goes
// through the process environment (Sound/SoundEngine/BfOpenAL.cpp setDirectChannels).
bool directChannels()
{
    const char* v = std::getenv("OPENBF2_DIRECT_CHANNELS");
    return !(v && v[0] == '0' && !v[1]);
}

void setDirectChannelsEnabled(bool on)
{
#ifdef _WIN32
    _putenv_s("OPENBF2_DIRECT_CHANNELS", on ? "1" : "0");   // also sets the Win32 process environment
#else
    setenv("OPENBF2_DIRECT_CHANNELS", on ? "1" : "0", 1);
#endif
}

// openbf2.rawMouse [CHOSEN, not recovered]: the same switch as the +rawMouse 1 launch option (setting
// GSRawMouse). IO/Input/MouseDevice.cpp reads it when the mouse starts and each time the mouse is
// activated again, so a change applies after the next focus change or level load, not instantly.
bool rawMouseWanted()
{
    return settings && settings->boolGet("GSRawMouse", false);
}

void setRawMouseWanted(bool on)
{
    if (settings)
        settings->boolSet("GSRawMouse", on);
}

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
// openbf2.rawMouse <0|1> - 1: Raw Input mouse backend. 0 (default): DirectInput as retail.
BF2_CONSOLE_PROPERTY_FN_NAMED("rawMouse", bool, true, rawMouseWanted(), setRawMouseWanted, kOpenBf2ConsoleTag)
// openbf2.audio.directChannels <0|1> - 1 (default): music and 2D sounds skip HRTF (OpenAL Soft only).
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.directChannels", bool, true, directChannels(),
                              setDirectChannelsEnabled, kOpenBf2ConsoleTag)
// openbf2.effects.bloodSync <0|1|2> - [CHOSEN, not recovered] where and when the local player's hits on
// remote soldiers show blood and flinch. 0 = retail (at once, on the tick position 1-2 ticks ahead of the
// model); 1 = at once, on the drawn model; 2 (default) = wait for the server, placed on the drawn model.
BF2_CONSOLE_PROPERTY_FN_NAMED("effects.bloodSync", int, true, client_net_settings::bloodSync(),
                              client_net_settings::setBloodSync, kOpenBf2ConsoleTag)

// [CHOSEN, not recovered] One switch per per-frame cache (Core/PerfCache.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.constants", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::Constants>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::Constants>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.nametags", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::NameTags>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::NameTags>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.markerlabels", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::MarkerLabels>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::MarkerLabels>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.markerrays", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::MarkerRays>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::MarkerRays>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.maplabels", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::MapLabels>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::MapLabels>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.vegshadow", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::VegShadow>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::VegShadow>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.hudtext", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::HudText>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::HudText>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.preload", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::Preload>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::Preload>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.pointatlas", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::PointAtlas>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::PointAtlas>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.roadinverse", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::RoadInverse>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::RoadInverse>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.lookups", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::Lookups>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::Lookups>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.labelquads", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::LabelQuads>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::LabelQuads>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.queuegroup", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::QueueGroup>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::QueueGroup>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.hudflush", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::HudFlush>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::HudFlush>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.cullcorners", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::CullCorners>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::CullCorners>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.boxcorners", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::BoxCornersKept>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::BoxCornersKept>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.shaderbits", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::ShaderBitsKept>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::ShaderBitsKept>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.labelmove", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::LabelMove>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::LabelMove>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.cullstill", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::CullStill>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::CullStill>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.nolights", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::NoLights>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::NoLights>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.textnodes", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::TextNodes>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::TextNodes>, kOpenBf2ConsoleTag)
// multithreading layer (Core/Mt/MtSwitches.h): openbf2.mt.<name> <int>, 0 = old path (build ).
#define BF2_MT_CONSOLE(NAME, ITEM)                                                                              \
    BF2_CONSOLE_PROPERTY_FN_NAMED(NAME, int, true, ::dice::hfe::mt::get<::dice::hfe::mt::ITEM>(), \
                                  ::dice::hfe::mt::set<::dice::hfe::mt::ITEM>, kOpenBf2ConsoleTag)
BF2_MT_CONSOLE("mt.log", Log)
BF2_MT_CONSOLE("mt.viewUpdate", ViewUpdate)
BF2_MT_CONSOLE("mt.packet", Packet)
BF2_MT_CONSOLE("mt.render", Render)
BF2_MT_CONSOLE("mt.pacing", Pacing)
BF2_MT_CONSOLE("mt.framesInFlight", FramesInFlight)
BF2_MT_CONSOLE("mt.workers", Workers)
BF2_MT_CONSOLE("mt.domain", Domain)
BF2_MT_CONSOLE("mt.shuffle", Shuffle)
BF2_MT_CONSOLE("mt.nametagUpdate", NametagUpdate)
BF2_MT_CONSOLE("mt.terrainCullEarly", TerrainCullEarly)
BF2_MT_CONSOLE("mt.objectsEarly", ObjectsEarly)
BF2_MT_CONSOLE("mt.ringObjects", RingObjects)
BF2_MT_CONSOLE("mt.ringUpdate", RingUpdate)
BF2_MT_CONSOLE("mt.ringSafe", RingSafe)
BF2_MT_CONSOLE("mt.ringView", RingView)
BF2_MT_CONSOLE("mt.ringParticles", RingParticles)
BF2_MT_CONSOLE("mt.ringTerrain", RingTerrain)
BF2_MT_CONSOLE("mt.ringWeather", RingWeather)
BF2_MT_CONSOLE("mt.ringUndergrowth", RingUndergrowth)
BF2_MT_CONSOLE("mt.ringNametags", RingNametags)
BF2_MT_CONSOLE("mt.ringExtractAsync", RingExtractAsync)
BF2_MT_CONSOLE("mt.cullJobs", CullJobs)
BF2_MT_CONSOLE("mt.passJobs", PassJobs)
BF2_MT_CONSOLE("mt.interpJobs", InterpJobs)
BF2_MT_CONSOLE("mt.lazyScope", LazyScope)
BF2_MT_CONSOLE("mt.maskJobs", MaskJobs)
BF2_MT_CONSOLE("mt.tickAlign", TickAlign)
BF2_MT_CONSOLE("mt.animJobs", AnimJobs)
BF2_MT_CONSOLE("mt.objectJobs", ObjectJobs)
BF2_MT_CONSOLE("mt.tailJobs", TailJobs)
BF2_MT_CONSOLE("mt.worldAnimJobs", WorldAnimJobs)
BF2_MT_CONSOLE("mt.aiThread", AiThread)
BF2_MT_CONSOLE("mt.interpFast", InterpFast)
BF2_MT_CONSOLE("mt.shadowEarly", ShadowEarly)
BF2_MT_CONSOLE("mt.abilityTicks", AbilityTicks)
BF2_MT_CONSOLE("mt.terrainAside", TerrainAside)
BF2_MT_CONSOLE("mt.passEarly", PassEarly)
BF2_MT_CONSOLE("mt.tailOverlap", TailOverlap)
BF2_MT_CONSOLE("mt.playerFrameOnce", PlayerFrameOnce)
BF2_MT_CONSOLE("mt.masksBeside", MasksBeside)
BF2_MT_CONSOLE("mt.spawnGroupTicks", SpawnGroupTicks)
BF2_MT_CONSOLE("mt.effectInputs", EffectInputs)
BF2_MT_CONSOLE("mt.historyAsync", HistoryAsync)
BF2_MT_CONSOLE("mt.materialTable", MaterialTable)
BF2_MT_CONSOLE("mt.queryFast", QueryFast)
BF2_MT_CONSOLE("mt.targetTicks", TargetTicks)
BF2_MT_CONSOLE("mt.groupMasksAside", GroupMasksAside)
BF2_MT_CONSOLE("mt.triggerTicks", TriggerTicks)
BF2_MT_CONSOLE("mt.queueList", QueueList)
BF2_MT_CONSOLE("mt.frustumMemo", FrustumMemo)
BF2_MT_CONSOLE("mt.hudJob", HudJob)
BF2_MT_CONSOLE("mt.frameRest", FrameRest)
BF2_MT_CONSOLE("mt.fenceLimit", FenceLimit)
BF2_MT_CONSOLE("mt.fewCores", FewCores)
BF2_MT_CONSOLE("mt.deviceRestore", DeviceRestore)
BF2_MT_CONSOLE("mt.passLights", PassLights)
BF2_MT_CONSOLE("mt.textureRefs", TextureRefs)
BF2_MT_CONSOLE("mt.streamClock", StreamClock)
BF2_MT_CONSOLE("mt.cullLoops", CullLoops)
BF2_MT_CONSOLE("mt.passSlices", PassSlices)
BF2_MT_CONSOLE("mt.heightClock", HeightClock)
BF2_MT_CONSOLE("mt.tagCamera", TagCamera)
BF2_MT_CONSOLE("mt.clientTriggers", ClientTriggers)
BF2_MT_CONSOLE("mt.tickLean", TickLean)
BF2_MT_CONSOLE("mt.tagParked", TagParked)
BF2_MT_CONSOLE("mt.fastStart", FastStart)
BF2_MT_CONSOLE("mt.loadAhead", LoadAhead)
BF2_MT_CONSOLE("mt.drawLean", DrawLean)
BF2_MT_CONSOLE("mt.queryLoops", QueryLoops)
BF2_MT_CONSOLE("mt.areaLean", AreaLean)
BF2_MT_CONSOLE("mt.crushLean", CrushLean)
BF2_MT_CONSOLE("mt.bspLoop", BspLoop)

// [CHOSEN, not recovered] openbf2.input.spreadMouseTicks <0|1> (IO/Input/MouseTickScale.h). Default 1.
BF2_CONSOLE_PROPERTY_FN_NAMED("input.spreadMouseTicks", bool, true, ::dice::hfe::io::mousetick::spreadMouseTicks(),
                              ::dice::hfe::io::mousetick::setSpreadMouseTicks, kOpenBf2ConsoleTag)

// Case-insensitive compare, defined in IO/Console/Console.cpp (console.help).
int compareIgnoreCase(const char* a, const char* b);
int compareIgnoreCase(const char* a, const char* b, int n);

// Client bindings. Access 1, so the typed in-game console can use them.

// openbf2.hud.killfeed.distance.show <0|1> - [CHOSEN, not recovered] the shot distance an OpenBF2 server sends
// (openbf2.sv.killfeed.distance.show) in the kill feed and the "you killed" line; 1 (default) shows it.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.distance.show", bool, true, killfeed_settings::killfeedDistance(),
                              killfeed_settings::setKillfeedDistance, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.headshot.show <0|1> - [CHOSEN, not recovered] HEADSHOT in the same lines when the
// killing hit was on the Human_head material; works on every server. 1 (default) shows it.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.headshot.show", bool, true, killfeed_settings::killfeedHeadshot(),
                              killfeed_settings::setKillfeedHeadshot, kOpenBf2ConsoleTag)

// openbf2.hud.killfeedIcons <0|1|2> - [CHOSEN, not recovered] inline kill feed icons: 0 text, 1 weapon and
// headshot icons, 2 (default) headshot icon only.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeedIcons", int, true, killfeed_settings::killfeedIcons(),
                              killfeed_settings::setKillfeedIcons, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.headshot.soundvolume <0-100> - [CHOSEN, not recovered] volume of the 2D cue for your own
// headshot; 100 (default), 0 = off.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.headshot.soundvolume", int, true,
                              killfeed_settings::killfeedHeadshotSoundVolume(),
                              killfeed_settings::setKillfeedHeadshotSoundVolume, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.headshot.soundlog <0|1> - [CHOSEN, not recovered] prints which headshot cue played and
// the weapon, projectile material and victim kit it was chosen from; 0 (default) = off.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.headshot.soundlog", bool, true,
                              killfeed_settings::killfeedHeadshotSoundLog(),
                              killfeed_settings::setKillfeedHeadshotSoundLog, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.icon.headshot / .destroyedvehicle <texture> - [CHOSEN, not recovered] kill feed icon
// textures relative to Menu/HUD/Texture/; a mod sets them in Menu/HUD/HudSetup/OpenBF2/Killfeed.con.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.icon.headshot", std::string, true,
                              killfeed_settings::killfeedHeadshotIcon(),
                              killfeed_settings::setKillfeedHeadshotIcon, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.icon.wallbang", std::string, true,
                              killfeed_settings::killfeedWallbangIcon(),
                              killfeed_settings::setKillfeedWallbangIcon, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.icon.ricochet", std::string, true,
                              killfeed_settings::killfeedRicochetIcon(),
                              killfeed_settings::setKillfeedRicochetIcon, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.icon.destroyedvehicle", std::string, true,
                              killfeed_settings::killfeedVehicleIcon(),
                              killfeed_settings::setKillfeedVehicleIcon, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.wallbang.show / .ricochet.show <0|1> - [CHOSEN, not recovered] #WALLBANG# / #RICOCHET# in kill
// lines when an OpenBF2 server marks a bullet kill through a wall / after a ricochet; 1 (default).
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.wallbang.show", bool, true, killfeed_settings::killfeedWallbang(),
                              killfeed_settings::setKillfeedWallbang, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.ricochet.show", bool, true, killfeed_settings::killfeedRicochet(),
                              killfeed_settings::setKillfeedRicochet, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.destroyedvehicle.show <0|1> - [CHOSEN, not recovered] "HELI DESTROYED" and so on in kill lines when
// an OpenBF2 server (openbf2.sv.killfeed.destroyedvehicle.show) says the kill destroyed the victim's vehicle; 1 (default).
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.destroyedvehicle.show", bool, true, killfeed_settings::killfeedVehicle(),
                              killfeed_settings::setKillfeedVehicle, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.vehicleexplosion.show <0|1> and .icon.vehicleexplosion <texture> - [CHOSEN, not recovered]
// #VEHICLEEXPLOSION# in kill lines when an OpenBF2 server (openbf2.sv.killfeed.vehicleexplosion.show) says the blast
// of a destroyed vehicle did the kill; 1 (default). The icon is looked up by vehicle type first.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.vehicleexplosion.show", bool, true,
                              killfeed_settings::killfeedVehicleExplosion(),
                              killfeed_settings::setKillfeedVehicleExplosion, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.icon.vehicleexplosion", std::string, true,
                              killfeed_settings::killfeedVehicleExplosionIcon(),
                              killfeed_settings::setKillfeedVehicleExplosionIcon, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.groupkills <0|1> - [CHOSEN, not recovered] kills of one killer with the same weapon and detail
// in one frame (an explosion, a vehicle with several passengers) are shown as one kill feed line; 1 (default).
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.groupkills", bool, true, killfeed_settings::killfeedGroupKills(),
                              killfeed_settings::setKillfeedGroupKills, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.groupkills.maxnames <1-64> - [CHOSEN, not recovered] most victim names on a grouped line; fewer
// when the line would pass the 256-entry text buffer (the rest shows as "+n"); 64 (default, no width limit).
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.groupkills.maxnames", int, true,
                              killfeed_settings::killfeedGroupKillsMaxNames(),
                              killfeed_settings::setKillfeedGroupKillsMaxNames, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.youdestroyedvehicle.show <0|1> - [CHOSEN, not recovered] the personal "You destroyed ..."
// line after your kill lines, from an OpenBF2 server; 1 (default).
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.youdestroyedvehicle.show", bool, true,
                              killfeed_settings::killfeedYouDestroyedVehicle(),
                              killfeed_settings::setKillfeedYouDestroyedVehicle, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.enemycommandercolor <0|1> - [CHOSEN, not recovered] 1 = an enemy commander's name in the
// kill feed is yellow, like your own; 0 (default) = enemy red.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.enemycommandercolor", bool, true,
                              killfeed_settings::killfeedEnemyCommanderColor(),
                              killfeed_settings::setKillfeedEnemyCommanderColor, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.artillerydistance <0|1> - [CHOSEN, not recovered] 1 = a commander's (artillery) kill shows
// its distance, from an OpenBF2 server; 0 (default) = no distance.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.artillerydistance", bool, true,
                              killfeed_settings::killfeedArtilleryDistance(),
                              killfeed_settings::setKillfeedArtilleryDistance, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.distance.minrange.<kind> / maxrange.<kind> <metres> - [CHOSEN, not recovered] the
// kill distance shows only within the range of the kill's kind: headshot (min 0), else destroyed vehicle
// (min 0), else longkill (min 150). maxrange 0 (default) = no upper limit.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.distance.minrange.headshot", int, true,
                              killfeed_settings::killfeedMinRangeHeadshot(),
                              killfeed_settings::setKillfeedMinRangeHeadshot, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.distance.minrange.vehicle", int, true,
                              killfeed_settings::killfeedMinRangeVehicle(),
                              killfeed_settings::setKillfeedMinRangeVehicle, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.distance.minrange.longkill", int, true,
                              killfeed_settings::killfeedMinRangeLongkill(),
                              killfeed_settings::setKillfeedMinRangeLongkill, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.distance.maxrange.headshot", int, true,
                              killfeed_settings::killfeedMaxRangeHeadshot(),
                              killfeed_settings::setKillfeedMaxRangeHeadshot, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.distance.maxrange.vehicle", int, true,
                              killfeed_settings::killfeedMaxRangeVehicle(),
                              killfeed_settings::setKillfeedMaxRangeVehicle, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.killfeed.distance.maxrange.longkill", int, true,
                              killfeed_settings::killfeedMaxRangeLongkill(),
                              killfeed_settings::setKillfeedMaxRangeLongkill, kOpenBf2ConsoleTag)

// The on-screen statistics share the member prefix "stats.". The console splits a command at its
// first dot, so these are members "stats.net" etc. of the openbf2 object, the same shape as retail's
// dotted members (renderer "soldier.debugCharacterMode", object "geometry.subGeometryCount").

// openbf2.stats.net - [CHOSEN, not recovered] the net-stat overlay; 1 shows it, 0 hides it.
// Always available; the overlay itself waits for a connection.
BF2_CONSOLE_PROPERTY_FN_NAMED("stats.net", bool, true, ::dice::hfe::getNetGraphOverlayMode(),
                              ::dice::hfe::setNetGraphOverlayMode, kOpenBf2ConsoleTag)

// openbf2.stats.perf - [CHOSEN, not recovered] a short frame-time summary (fps and frame time, CPU
// and GPU split, likely limit, draw calls); 1 shows it, 0 hides it. Measures only while it is on.
BF2_CONSOLE_PROPERTY_FN_NAMED("stats.perf", bool, true, ::dice::hfe::getPerfGraphOverlayMode(),
                              ::dice::hfe::setPerfGraphOverlayMode, kOpenBf2ConsoleTag)

// openbf2.stats.frame - [CHOSEN, not recovered] the full per-stage timing breakdown on screen; 1 shows
// it, 0 hides it. The log file is openbf2.stats.frame.log.
BF2_CONSOLE_PROPERTY_FN_NAMED("stats.frame", bool, true, ::dice::hfe::getFrameTimingOverlayMode(),
                              ::dice::hfe::setFrameTimingOverlayMode, kOpenBf2ConsoleTag)

// openbf2.stats.audio - [CHOSEN, not recovered] the Sound.showStats text (provider, voices, buffers,
// volumes, listener) in the stats column; 1 shows it, 0 hides it.
BF2_CONSOLE_PROPERTY_FN_NAMED("stats.audio", bool, true, ::dice::hfe::getAudioStatsOverlayMode(),
                              ::dice::hfe::setAudioStatsOverlayMode, kOpenBf2ConsoleTag)

// openbf2.stats.<name>.log - [CHOSEN, not recovered] writes the block to a log file without the overlay
// (default 0). frame: the frame-timing log (BF2_FRAME_TIMING_LOG); the others: ConsoleLogs\stats-<name>-
// <date>-<time>.log, once a second.
BF2_CONSOLE_PROPERTY_FN_NAMED("stats.net.log", bool, true, ::dice::hfe::getNetLogMode(),
                              ::dice::hfe::setNetLogMode, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("stats.perf.log", bool, true, ::dice::hfe::getPerfLogMode(),
                              ::dice::hfe::setPerfLogMode, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("stats.frame.log", bool, true, ::dice::hfe::getFrameLogMode(),
                              ::dice::hfe::setFrameLogMode, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("stats.audio.log", bool, true, ::dice::hfe::getAudioLogMode(),
                              ::dice::hfe::setAudioLogMode, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("stats.fireRate.log", bool, true, ::dice::hfe::getFireRateLogMode(),
                              ::dice::hfe::setFireRateLogMode, kOpenBf2ConsoleTag)

// openbf2.stats.showall - [CHOSEN, not recovered] 1 turns every stats block on, 0 turns all off.
BF2_CONSOLE_PROPERTY_FN_NAMED("stats.showall", bool, true, ::dice::hfe::getAllStatsOverlayMode(),
                              ::dice::hfe::setAllStatsOverlayMode, kOpenBf2ConsoleTag)

// openbf2.debug.stats.* - [CHOSEN, not recovered] detailed timing breakdowns for performance work,
// kept out of the stats.* summaries and out of stats.showall. Each shows a block under stats.frame
// and adds its columns to the frame-timing log.
// openbf2.debug.stats.frame.sevent: the sim "events" stage split into event manager, triggers, game
// logic, the remote-player loop and its fire messages, with per-frame counts.
BF2_CONSOLE_PROPERTY_FN_NAMED("debug.stats.frame.sevent", bool, true, ::dice::hfe::getDebugEventsOverlayMode(),
                              ::dice::hfe::setDebugEventsOverlayMode, kOpenBf2ConsoleTag)
// openbf2.suppression.effectScale <0..2> - [CHOSEN, not recovered] how strong the suppression blur, darkening
// and sound are, together; 1 (default), 0 = no effect.
BF2_CONSOLE_PROPERTY_FN_NAMED("suppression.effectScale", float, true, ::dice::hfe::suppression::effectScale(),
                              ::dice::hfe::suppression::setEffectScale, kOpenBf2ConsoleTag)

// openbf2.suppression.sound <file> - [CHOSEN, not recovered] the sound that loops with the suppression
// meter, e.g. Common/Sound/tinnitus.wav; blank or none (default): no sound.
BF2_CONSOLE_PROPERTY_FN_NAMED("suppression.sound", std::string, true, ::dice::hfe::suppression::soundFile(),
                              ::dice::hfe::suppression::setSoundFile, kOpenBf2ConsoleTag)

// openbf2.console.* - [CHOSEN, not recovered] which HUD chat lines are also copied into the console
// when they leave the HUD (Menu/HudChat.cpp). 1 copies them (retail), 0 keeps them out of the
// console; the HUD shows them either way. console.mute 1 silences every category at once and 0
// restores the per-category settings. The filter only hides lines (also ones already printed), so
// mute 0 brings them back; console.clear empties the whole history; console.dump saves the lines
// shown to a text file in ConsoleLogs; console.log [name] writes every new line to a file there
// until it is stopped.
namespace {
using ::dice::hfe::hud::ConsoleChatCategory;
int  consoleCategory(ConsoleChatCategory c)            { return ::dice::hfe::hud::getConsoleChatCategory(c) ? 1 : 0; }
void setConsoleCategory(ConsoleChatCategory c, int on) { ::dice::hfe::hud::setConsoleChatCategory(c, on != 0); }
int  consoleChat()           { return consoleCategory(::dice::hfe::hud::ConsoleChatChat); }
void setConsoleChat(int on)  { setConsoleCategory(::dice::hfe::hud::ConsoleChatChat, on); }
int  consoleKills()          { return consoleCategory(::dice::hfe::hud::ConsoleChatKills); }
void setConsoleKills(int on) { setConsoleCategory(::dice::hfe::hud::ConsoleChatKills, on); }
int  consoleEvents()          { return consoleCategory(::dice::hfe::hud::ConsoleChatEvents); }
void setConsoleEvents(int on) { setConsoleCategory(::dice::hfe::hud::ConsoleChatEvents, on); }
int  consoleRadio()          { return consoleCategory(::dice::hfe::hud::ConsoleChatRadio); }
void setConsoleRadio(int on) { setConsoleCategory(::dice::hfe::hud::ConsoleChatRadio, on); }
int  consolePersonal()          { return consoleCategory(::dice::hfe::hud::ConsoleChatPersonal); }
void setConsolePersonal(int on) { setConsoleCategory(::dice::hfe::hud::ConsoleChatPersonal, on); }
int  consoleMute()          { return ::dice::hfe::hud::getConsoleChatMute() ? 1 : 0; }
void setConsoleMute(int on) { ::dice::hfe::hud::setConsoleChatMute(on != 0); }
// console.clear: empties the console history, as GameLogic::clearConsole does on a level load
// (history limit to zero and back), without its thirty blank lines.
void consoleClear()
{
    ::dice::hfe::io::OldConsole* const console = ::dice::hfe::io::mainConsole;
    if (!console)
        return;
    const int maxHistory = console->getMaxHistorySize();
    console->setMaxHistorySize(0);
    console->setMaxHistorySize(maxHistory);
}
// The local date and time as YYYYMMDD-HHMMSS, for file names.
std::string timeStamp()
{
    const std::time_t now = std::time(0);
    char stamp[32] = "unknown-time";
    if (const std::tm* local = std::localtime(&now))
        std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", local);
    return stamp;
}

// ConsoleLogs\<fileName> under the game folder (the working directory); creates the folder.
std::string consoleLogsPath(const std::string& fileName)
{
#if defined(_WIN32)
    _mkdir("ConsoleLogs");
    return "ConsoleLogs\\" + fileName;
#else
    mkdir("ConsoleLogs", 0755);
    return "ConsoleLogs/" + fileName;
#endif
}

// console.dump: writes the console lines the filter shows to ConsoleLogs\console-<date>-<time>.txt
// under the game folder (the working directory) and reports the path in the console.
void consoleDump()
{
    ::dice::hfe::io::OldConsole* const console = ::dice::hfe::io::mainConsole;
    if (!console)
        return;
    std::vector<std::string> lines;
    console->copyVisibleLines(lines);

    const std::string path = consoleLogsPath("console-" + timeStamp() + ".txt");
    std::FILE* file = std::fopen(path.c_str(), "w");
    if (!file)
    {
        console->output("openbf2.console.dump: could not write " + path + "\n");
        return;
    }
    for (std::size_t i = 0; i < lines.size(); ++i)
        std::fprintf(file, "%s\n", lines[i].c_str());
    std::fclose(file);
    char count[32];
    std::sprintf(count, "%u", static_cast<unsigned int>(lines.size()));
    console->output("openbf2.console.dump: " + std::string(count) + " lines written to " + path + "\n");
}

// console.log: writes every new console line to a file as it arrives, whatever the filters hide.
std::FILE*  g_consoleLogFile = 0;
std::string g_consoleLogPath;

void consoleLogfileStop()
{
    if (!g_consoleLogFile)
        return;
    ::dice::hfe::io::setOutputLogFile(0);
    std::fclose(g_consoleLogFile);
    g_consoleLogFile = 0;
    if (::dice::hfe::io::mainConsole)
        ::dice::hfe::io::mainConsole->output("openbf2.console.log: stopped, saved to "
                                             + g_consoleLogPath + "\n");
}

// Starts logging to ConsoleLogs\<fileName>, appending when the file exists.
void consoleLogfileStart(const std::string& fileName)
{
    consoleLogfileStop();
    const std::string path = consoleLogsPath(fileName);
    std::FILE* file = std::fopen(path.c_str(), "a");
    if (!file)
    {
        if (::dice::hfe::io::mainConsole)
            ::dice::hfe::io::mainConsole->output("openbf2.console.log: could not open " + path + "\n");
        return;
    }
    std::fprintf(file, "# BF2 console log, started %s\n", timeStamp().c_str());
    g_consoleLogFile = file;
    g_consoleLogPath = path;
    ::dice::hfe::io::setOutputLogFile(file);
    if (::dice::hfe::io::mainConsole)
        ::dice::hfe::io::mainConsole->output("openbf2.console.log: logging to " + path + "\n");
}

// openbf2.console.log with no name: starts a new console-log-<date>-<time>.txt, or stops the
// running log.
void consoleLogfileToggle()
{
    if (g_consoleLogFile)
        consoleLogfileStop();
    else
        consoleLogfileStart("console-log-" + timeStamp() + ".txt");
}

// openbf2.console.log <name>: "0" stops; any other name logs to ConsoleLogs\<name>.txt. Path
// separators and ':' become '_', so the file always lands in ConsoleLogs.
void consoleLogfileNamed(const std::string& name)
{
    if (name == "0")
    {
        consoleLogfileStop();
        return;
    }
    std::string fileName = name;
    for (std::size_t i = 0; i < fileName.size(); ++i)
        if (fileName[i] == '\\' || fileName[i] == '/' || fileName[i] == ':')
            fileName[i] = '_';
    if (fileName.empty())
        fileName = "console-log-" + timeStamp();
    const std::string::size_type dot = fileName.rfind('.');
    if (dot == std::string::npos || dot == 0)
        fileName += ".txt";
    consoleLogfileStart(fileName);
}
} // anonymous namespace

// A zero-argument command whose console spelling contains a dot. Same generated shape as
// BF2_CONSOLE_METHOD_0_STATIC_ACTIVE, with the quoted name of BF2_CC_HEAD_NAMED. Local to this file.
#define OPENBF2_CONSOLE_METHOD_0_NAMED(fnNameLiteral, target, listTag)                             \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD_NAMED(fnNameLiteral, 0, 0, 0, "void", false)                                       \
    BF2_CC_TAIL(0, listTag)                                                                        \
    virtual bool isObjectActive() const { return true; }                                           \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        if (m_argCount != 0) return;                                                               \
        m_hasReturnValue = false;                                                                  \
        target();                                                                                  \
    }                                                                                              \
    virtual void setArgFromString(int, const std::string&) { }                                     \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

BF2_CONSOLE_PROPERTY_FN_NAMED("console.chat", bool, true, consoleChat(), setConsoleChat, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("console.kills", bool, true, consoleKills(), setConsoleKills, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("console.events", bool, true, consoleEvents(), setConsoleEvents, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("console.radio", bool, true, consoleRadio(), setConsoleRadio, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("console.personal", bool, true, consolePersonal(), setConsolePersonal,
                              kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("console.mute", bool, true, consoleMute(), setConsoleMute, kOpenBf2ConsoleTag)
// openbf2.console.TABfirststructonly <0|1> - [CHOSEN, not recovered] Tab lists only the next level of
// openbf2.* names (IO/Console/Console.h); 0 (default) lists every full name.
BF2_CONSOLE_PROPERTY_FN_NAMED("console.TABfirststructonly", bool, true, ::dice::hfe::io::tabFirstStructOnly(),
                              ::dice::hfe::io::setTabFirstStructOnly, kOpenBf2ConsoleTag)
// openbf2.console.didYouMean <0|1> - [CHOSEN, not recovered] list matching commands after an unknown one.
BF2_CONSOLE_PROPERTY_FN_NAMED("console.didYouMean", bool, true, ::dice::hfe::io::didYouMean(),
                              ::dice::hfe::io::setDidYouMean, kOpenBf2ConsoleTag)
// openbf2.console.blueHelp <0|1> - [CHOSEN, not recovered] help text and command lists in blue.
BF2_CONSOLE_PROPERTY_FN_NAMED("console.blueHelp", bool, true, ::dice::hfe::io::blueHelp(),
                              ::dice::hfe::io::setBlueHelp, kOpenBf2ConsoleTag)
// openbf2.console.rowColours <0|1> and openbf2.console.*Colour <RRGGBB|default> - [CHOSEN, not
// recovered] banded rows and the console's text colours (IO/Console/Console.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("console.rowColours", bool, true, ::dice::hfe::io::rowColours(),
                              ::dice::hfe::io::setRowColours, kOpenBf2ConsoleTag)
#define OPENBF2_CONSOLE_COLOUR(nameLiteral, setter, id)                                            \
    namespace {                                                                                    \
    void setter(const std::string& value)                                                          \
    {                                                                                              \
        ::dice::hfe::io::setConsoleColour(::dice::hfe::io::id, value);                             \
    }                                                                                              \
    }                                                                                              \
    BF2_CONSOLE_PROPERTY_FN_NAMED(nameLiteral, std::string, true,                                  \
                                  ::dice::hfe::io::consoleColourText(::dice::hfe::io::id), setter, \
                                  kOpenBf2ConsoleTag)
OPENBF2_CONSOLE_COLOUR("console.textColour1", setTextColour1, kConsoleColourText1)
OPENBF2_CONSOLE_COLOUR("console.textColour2", setTextColour2, kConsoleColourText2)
OPENBF2_CONSOLE_COLOUR("console.helpColour1", setHelpColour1, kConsoleColourHelp1)
OPENBF2_CONSOLE_COLOUR("console.helpColour2", setHelpColour2, kConsoleColourHelp2)
OPENBF2_CONSOLE_COLOUR("console.errorColour", setErrorColour, kConsoleColourError)
OPENBF2_CONSOLE_COLOUR("console.suggestionColour", setSuggestionColour, kConsoleColourSuggestion)
OPENBF2_CONSOLE_COLOUR("console.valueColour", setValueColour, kConsoleColourValue)
OPENBF2_CONSOLE_METHOD_0_NAMED("console.clear", consoleClear, kOpenBf2ConsoleTag)
OPENBF2_CONSOLE_METHOD_0_NAMED("console.dump", consoleDump, kOpenBf2ConsoleTag)

// A command taking zero arguments or one string. Same shape as the macro above, with
// BF2_CONSOLE_METHOD_1_RET_ACTIVE's raw string argument. Local to this file.
#define OPENBF2_CONSOLE_METHOD_0_1_STRING_NAMED(fnNameLiteral, target0, target1, listTag)           \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD_NAMED(fnNameLiteral, 0, 0, 1, "void", false)                                       \
            m_argTypes[0] = "std::string";                                                         \
    BF2_CC_TAIL(1, listTag)                                                                        \
    virtual bool isObjectActive() const { return true; }                                           \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        m_hasReturnValue = false;                                                                  \
        if (m_argCount == 0)                                                                       \
            target0();                                                                             \
        else if (m_argCount == 1)                                                                  \
            target1(BF2_CC_ARG(std::string, 0));                                                   \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(std::string, 1)                                                             \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

OPENBF2_CONSOLE_METHOD_0_1_STRING_NAMED("console.log", consoleLogfileToggle, consoleLogfileNamed,
                                        kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.testlines [1-4] - [CHOSEN, not recovered] sample kill feed lines on your own HUD.
// openbf2.hud.killfeed.reloadlexicon - [CHOSEN, not recovered] reads the lexicon files again.
namespace {
void killfeedConsoleLine(const std::string& line)
{
    if (::dice::hfe::io::mainConsole) ::dice::hfe::io::mainConsole->output(line + "\n");
}
void killfeedTestLines() { killfeedConsoleLine(::dice::hfe::hud::showKillfeedTestPage(1)); }
void killfeedTestLinesPage(const std::string& page)
{
    killfeedConsoleLine(::dice::hfe::hud::showKillfeedTestPage(std::atoi(page.c_str())));
}
void killfeedReloadLexicon()
{
    std::string report;
    ::dice::hfe::reloadLocalization(report);
    killfeedConsoleLine(report);
}
} // anonymous namespace
OPENBF2_CONSOLE_METHOD_0_1_STRING_NAMED("hud.killfeed.testlines", killfeedTestLines, killfeedTestLinesPage,
                                        kOpenBf2ConsoleTag)
OPENBF2_CONSOLE_METHOD_0_NAMED("hud.killfeed.reloadlexicon", killfeedReloadLexicon, kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.headshot.nohelmet [kit] - [CHOSEN, not recovered] kits whose soldiers wear no helmet,
// for the headshot cue's "_nohelmet" sounds (Game/Main/KillfeedSettings.h). A kit name adds it, "0" clears
// the list, no argument prints the list.
namespace {
void killfeedNoHelmetList()
{
    if (::dice::hfe::io::mainConsole)
        ::dice::hfe::io::mainConsole->output("openbf2.hud.killfeed.headshot.nohelmet: "
                                             + killfeed_settings::killfeedNoHelmetKits() + "\n");
}
void killfeedNoHelmetAdd(const std::string& kit) { killfeed_settings::addKillfeedNoHelmetKit(kit); }
}
OPENBF2_CONSOLE_METHOD_0_1_STRING_NAMED("hud.killfeed.headshot.nohelmet", killfeedNoHelmetList,
                                        killfeedNoHelmetAdd, kOpenBf2ConsoleTag)

// console.list: prints every registered openbf2.* client command with a one-line description.
// The names come from the binding list itself, so a command without an entry below still shows.
namespace {
const char* commandDescription(const std::string& name)
{
    static const char* const table[][2] = {
        { "effects.bloodSync", "0-2  when and where your hits show blood and flinch" },
        { "input.rawMouse",   "1/0  read the mouse through Raw Input instead of DirectInput" },
        { "callout.reload", "1/0  your own \"reloading\" shout (default 1)" },
        { "callout.reloadLaunchers", "1/0  reload shout of grenade launchers (default 0)" },
        { "callout.reloadMinInterval", "s  time between your reload shouts per weapon (default 3)" },
        { "callout.packOnlyWhenEmpty", "1/0  out of ammo/heal only when no pack is left (default 1)" },
        { "callout.recharging", "1/0  \"recharging\" at the shock paddles (default 0)" },
        { "audio.ownSpotCleanVoice", "1/0  your spot shout in your clean voice (default 1)" },
        { "audio.ownRequestCleanVoice", "1/0  your requests, orders and confirms in your clean voice (default 1)" },
        { "spot.grenade", "1/0  grenade spotting with the comm rose (default 1)" },
        { "spot.ownGrenade", "1/0  your own grenade can be spotted (default 1)" },
        { "spot.grenadeLaunchers", "1/0  launcher grenades can be spotted (default 0)" },
        { "spot.grenadeRange", "m  comm rose spots a live grenade only this close (default 20)" },
        { "stats.net",        "1/0  ping, tick, interp, traffic and loss" },
        { "stats.perf",       "1/0  fps, frame time, CPU/GPU split, draw calls, graphics API" },
        { "stats.frame",      "1/0  time per main-loop and render stage" },
        { "stats.net.log",    "1/0  write the net block to a log file (default 0)" },
        { "stats.perf.log",   "1/0  write the perf block to a log file (default 0)" },
        { "stats.frame.log",  "1/0  write the frame-timing log (default 0)" },
        { "stats.audio.log",  "1/0  write the audio block to a log file (default 0)" },
        { "stats.fireRate.log", "1/0  write the fire-rate block to a log file (default 0)" },
        { "stats.audio",      "1/0  sound engine statistics (as Sound.showStats)" },
        { "stats.fireRate",   "1/0  weapon, fire mode, set and measured rate of your shots" },
        { "fireRateInfo",     "weapon  fire-rate list and live changes of one weapon" },
        { "sv.fireRate",      "weapon rpm [all|single|burst|auto|n]  change a rate live (server)" },
        { "sv.fireRateReset", "weapon|all  back to the weapon files' rates (server)" },
        { "stats.showall",    "1/0  every stats block on or off" },
        { "debug.stats.frame.sevent", "1/0  sim sevent stage split, plus the timing log" },
        { "suppression.effectScale", "0..2  strength of the suppression blur, darkening and sound" },
        { "suppression.sound", "file  looping suppression sound; none = silent" },
        { "suppression.debugRing", "1/0  red lines on the suppression circle" },
        { "console.chat",     "1/0  chat lines in the console" },
        { "console.kills",    "1/0  kill lines in the console" },
        { "console.events",   "1/0  game and server messages in the console" },
        { "console.radio",    "1/0  radio commands in the console" },
        { "console.personal", "1/0  commander chat, notices, votes, requests in the console" },
        { "console.mute",     "1/0  hide or show all chat history in the console" },
        { "console.TABfirststructonly", "1/0  Tab lists only the next level of openbf2.*" },
        { "console.didYouMean", "1/0  list matching commands after an unknown one" },
        { "console.blueHelp", "1/0  help text and command lists in blue" },
        { "console.rowColours", "1/0  lines alternate between two colours" },
        { "console.textColour1", "RRGGBB|default  ordinary lines, first row colour" },
        { "console.textColour2", "RRGGBB|default  ordinary lines, second row colour" },
        { "console.helpColour1", "RRGGBB|default  help and lists, first row colour" },
        { "console.helpColour2", "RRGGBB|default  help and lists, second row colour" },
        { "console.errorColour", "RRGGBB|default  errors" },
        { "console.suggestionColour", "RRGGBB|default  Tab lists" },
        { "console.valueColour", "RRGGBB|default  command answers" },
        { "console.clear",    "     empty the console (also Ctrl+L)" },
        { "console.dump",     "     save the shown console lines to ConsoleLogs" },
        { "console.log",      "[name|0]  log every new line to ConsoleLogs; again or 0 stops" },
        { "sv.vehicleAbility.tickScale", "1/0  medic/engineer/support aura from a vehicle: same speed at every tick rate" },
        { "sv.tickrate.fixes", "1/0  barbed wire damage and short tick windows: same at every tick rate" },
        { "console.list",     "     this list" },
        { "console.help",     "<command>  explain one command and show its value" },
        { "console.alias",    "[name [\"command\"]]  list, show or set a short alias" },
        { "console.unalias",  "<name>  remove an alias" } };
    for (std::size_t i = 0; i < sizeof(table) / sizeof(table[0]); ++i)
        if (name == table[i][0])
            return table[i][1];
    return "";
}

// Tags the lines printed while it lives as help text (openbf2.console.blueHelp).
struct HelpColourScope
{
    unsigned char saved;
    HelpColourScope() : saved(::dice::hfe::io::currentOutputTag())
    {
        ::dice::hfe::io::setOutputTag(::dice::hfe::io::helpOutputTag());
    }
    ~HelpColourScope() { ::dice::hfe::io::setOutputTag(saved); }
};

void consoleList()
{
    const HelpColourScope helpColour;
    ::dice::hfe::io::OldConsole* const console = ::dice::hfe::io::mainConsole;
    if (!console)
        return;
    const ConsoleObjectList& bindings = consoleBindingList(kOpenBf2ConsoleTag);
    std::string text;
    for (ConsoleObjectList::const_iterator it = bindings.begin(); it != bindings.end(); ++it)
    {
        const std::string name = (*it)->getFunctionName();
        std::string padded = "openbf2." + name;
        if (padded.size() < 26)
            padded.append(26 - padded.size(), ' ');
        text += padded + " " + commandDescription(name) + "\n";
    }
    console->output(text);
}
// console.help <command>: the longer text for one openbf2.* command, and its current value when it
// is a property. Accepts the name with or without "openbf2.".
const char* commandHelp(const std::string& name)
{
    static const char* const table[][2] = {
        { "stats.net", "Shows ping, tick rate, interpolation and extrapolation time, packets and\n"
                       "kB/s in and out, and packet loss of the connection to the server, in light\n"
                       "green at the left edge. Needs a server." },
        { "stats.perf", "Shows fps with average and worst frame time, how the frame splits between\n"
                        "game logic, rendering and the game.lockFps wait, Present and GPU wait with a\n"
                        "guess at the limit (CPU, GPU or CAP), draw calls, and the graphics API\n"
                        "(native Direct3D 9, DXVK or another d3d9.dll). Averaged over about 2 s." },
        { "stats.frame", "Shows the time of every main-loop stage and every render stage in ms per\n"
                         "frame. The log file is stats.frame.log." },
        { "stats.frame.log", "1 writes one line per ~2 s to the frame-timing log (BF2_FRAME_TIMING_LOG, or\n"
                             "frame-timing.log); 0 stops it. The overlay does not need it. The\n"
                             "environment variable BF2_FRAME_TIMING=1 starts the log at launch." },
        { "stats.net.log", "1 writes the stats.net lines once a second to ConsoleLogs\\stats-net-<date>-<time>.log,\n"
                           "0 stops. The overlay does not need it. Same for stats.perf.log,\n"
                           "stats.audio.log and stats.fireRate.log." },
        { "debug.stats.frame.sevent", "Splits the events stage of the stats.frame sim split (the start of each\n"
                                "sim step) into the event manager, triggers, game logic, the loop that\n"
                                "replays other players' reload, sprint and fire state onto their\n"
                                "vehicles, in ms per frame. The loop is split further into sorting\n"
                                "the player list, the reload, sprint and fire messages it sends, and\n"
                                "its own work. Also shows per frame how many players in vehicles the\n"
                                "loop visits and how many reload, sprint and fire messages it sends.\n"
                                "Also written to the frame-timing log." },
        { "stats.audio", "Shows the sound engine statistics: provider, quality, playing and waiting\n"
                         "samples, voices, buffer memory, volumes, Doppler and listener position." },
        { "stats.fireRate", "Shows the weapon you hold, its fire mode and fire-rate list entry, the rate\n"
                            "it is set to and where that comes from, the ideal ticks per round, and\n"
                            "the rate measured from your shots (now and the previous burst)." },
        { "stats.showall", "1 turns every stats block on, 0 turns them all off. Blocks that do not\n"
                           "fit in one column continue in a second column." },
        { "console.chat", "1 shows all, team and squad chat in the console, 0 hides it. Hidden\n"
                          "lines come back when it is set to 1 again. The HUD is not affected." },
        { "console.kills", "1 shows kill lines in the console, 0 hides them." },
        { "console.events", "1 shows game and server messages (overrun, flags, round info) in the\n"
                            "console, 0 hides them." },
        { "console.radio", "1 shows radio commands in the console, 0 hides them." },
        { "console.personal", "1 shows commander chat, notices such as \"you were killed by\", votes\n"
                              "and requests in the console, 0 hides them." },
        { "console.mute", "1 hides all chat history in the console, 0 shows it again with the\n"
                          "per-category settings. Aliases: stfu = mute 1, speak = mute 0." },
        { "console.TABfirststructonly", "1 makes the second Tab after openbf2. list only the next level\n"
                                        "(openbf2.hud., openbf2.stats., ...), 0 lists every name.\n"
                                        "Kept across starts by a line in the mod's\n"
                                        "Settings/openbf2-clientsettings.con." },
        { "console.didYouMean", "1 (default): an unknown command of three characters or more is followed\n"
                                "by the commands that contain it, e.g. type: thirdperson" },
        { "console.blueHelp", "1 (default): help text, the command list and the did-you-mean list are\n"
                              "blue. 0: the plain console colour." },
        { "console.clear", "Empties the console history. Ctrl+L does the same." },
        { "console.dump", "Saves the lines the console shows now to\n"
                          "ConsoleLogs\\console-<date>-<time>.txt in the game folder." },
        { "console.log", "No name: starts logging every new console line to\n"
                         "ConsoleLogs\\console-log-<date>-<time>.txt; run it again to stop.\n"
                         "With a name: logs to ConsoleLogs\\<name>.txt (appending). 0 stops." },
        { "callout.reload", "1/0  your own \"reloading\" shout (default 1)" },
        { "callout.reloadLaunchers", "1/0  reload shout of grenade launchers (default 0)" },
        { "callout.reloadMinInterval", "s  time between your reload shouts per weapon (default 3)" },
        { "callout.packOnlyWhenEmpty", "1/0  out of ammo/heal only when no pack is left (default 1)" },
        { "callout.recharging", "1/0  \"recharging\" at the shock paddles (default 0)" },
        { "audio.ownSpotCleanVoice", "1/0  your spot shout in your clean voice (default 1)" },
        { "audio.ownRequestCleanVoice", "1/0  your requests, orders and confirms in your clean voice (default 1)" },
        { "spot.grenade", "1/0  grenade spotting with the comm rose (default 1)" },
        { "spot.ownGrenade", "1/0  your own grenade can be spotted (default 1)" },
        { "spot.grenadeLaunchers", "1/0  launcher grenades can be spotted (default 0)" },
        { "spot.grenadeRange", "The comm rose \"Spotted\" shouts \"incoming grenade\" for a live grenade\n"
                               "near your crosshair only within this many metres (1-100, default 20)." },
        { "input.rawMouse", "1 reads the mouse through Raw Input, 0 through DirectInput (retail).\n"
                            "The +rawMouse launch option wins." },
        { "sv.vehicleAbility.tickScale", "1 (default): the in-vehicle heal, repair and ammo aura gives the same amount per\n"
                                       "second at every tick rate. 0: the full amount on every tick (4x at 120 Hz)." },
        { "sv.tickrate.fixes", "1 (default): barbed wire damage and the pack pick-up, projectile and run-over tick\n"
                               "windows are the same at every tick rate. 0: the retail tick counts." },
        { "console.list", "Lists every openbf2.* command with a one-line description." },
        { "console.help", "openbf2.console.help <command> explains one command." },
        { "console.alias", "No arguments: lists every alias. A name: shows it. A name and a command\n"
                           "(in quotes when it has spaces): sets it, e.g.\n"
                           "openbf2.console.alias perf \"openbf2.stats.perf\" then type: perf 1\n"
                           "Saved in OpenBF2Aliases.con in the Battlefield 2 documents folder." },
        { "console.unalias", "openbf2.console.unalias <name> removes an alias." } };
    for (std::size_t i = 0; i < sizeof(table) / sizeof(table[0]); ++i)
        if (name == table[i][0])
            return table[i][1];
    return 0;
}

void consoleHelpNamed(const std::string& rawName)
{
    const HelpColourScope helpColour;
    ::dice::hfe::io::OldConsole* const console = ::dice::hfe::io::mainConsole;
    if (!console)
        return;
    std::string name = rawName;
    if (name.size() > 8 && compareIgnoreCase(name.c_str(), "openbf2.", 8) == 0)
        name.erase(0, 8);
    const ConsoleObjectList& bindings = consoleBindingList(kOpenBf2ConsoleTag);
    for (ConsoleObjectList::const_iterator it = bindings.begin(); it != bindings.end(); ++it)
    {
        const std::string binding = (*it)->getFunctionName();
        if (compareIgnoreCase(binding.c_str(), name.c_str()) != 0)
            continue;
        std::string text = "openbf2." + binding + "  " + commandDescription(binding) + "\n";
        if (const char* help = commandHelp(binding))
            text += std::string(help) + "\n";
        if ((*it)->isSetGet())
        {
            std::string args[1];
            text += "Current value: " + (*it)->execute(args, 0) + "\n";
        }
        console->output(text);
        return;
    }
    console->output("openbf2.console.help: no openbf2 command named '" + rawName
                    + "'. openbf2.console.list shows them all.\n");
}

void consoleHelp()
{
    const HelpColourScope helpColour;
    if (::dice::hfe::io::mainConsole)
        ::dice::hfe::io::mainConsole->output(
            "openbf2.console.help <command>, for example openbf2.console.help stats.perf.\n"
            "openbf2.console.list shows every openbf2 command.\n");
}
} // anonymous namespace
OPENBF2_CONSOLE_METHOD_0_NAMED("console.list", consoleList, kOpenBf2ConsoleTag)
OPENBF2_CONSOLE_METHOD_0_1_STRING_NAMED("console.help", consoleHelp, consoleHelpNamed, kOpenBf2ConsoleTag)

// console.alias / console.unalias - [CHOSEN, not recovered] the cut BF2 console alias feature brought
// back (IO/Console/Console.cpp): with no arguments alias lists every alias, with a name it shows that
// one, with a name and a command it sets it ("openbf2.console.alias perf \"openbf2.stats.perf 1\"").
namespace {
void consoleOut(const std::string& text)
{
    if (::dice::hfe::io::mainConsole)
        ::dice::hfe::io::mainConsole->output(text);
}

void consoleAliasList() { consoleOut(::dice::hfe::io::listConsoleAliases()); }

void consoleAliasShow(const std::string& name)
{
    const std::string* command = ::dice::hfe::io::findConsoleAlias(name);
    consoleOut(command ? name + " = " + *command + "\n" : "No alias named '" + name + "'.\n");
}

void consoleAliasSet(const std::string& name, const std::string& command)
{
    std::string error;
    if (::dice::hfe::io::setConsoleAlias(name, command, error))
        consoleOut("alias " + name + " = " + command + "\n");
    else
        consoleOut(error + "\n");
}

void consoleUnalias(const std::string& name)
{
    consoleOut(::dice::hfe::io::removeConsoleAlias(name) ? "Removed alias '" + name + "'.\n"
                                                          : "No alias named '" + name + "'.\n");
}
} // anonymous namespace

// Zero, one or two string arguments. Same shape as OPENBF2_CONSOLE_METHOD_0_1_STRING_NAMED.
#define OPENBF2_CONSOLE_METHOD_0_2_STRING_NAMED(fnNameLiteral, target0, target1, target2, listTag)  \
namespace {                                                                                        \
class BF2_CC_NAME : public ::dice::hfe::ConsoleObjectBaseImpl                                      \
{                                                                                                  \
    BF2_CC_HEAD_NAMED(fnNameLiteral, 0, 0, 2, "void", false)                                       \
            m_argTypes[0] = "std::string";                                                         \
            m_argTypes[1] = "std::string";                                                         \
    BF2_CC_TAIL(2, listTag)                                                                        \
    virtual bool isObjectActive() const { return true; }                                           \
    virtual void executeObjectMethod()                                                             \
    {                                                                                              \
        m_hasReturnValue = false;                                                                  \
        if (m_argCount == 0)                                                                       \
            target0();                                                                             \
        else if (m_argCount == 1)                                                                  \
            target1(BF2_CC_ARG(std::string, 0));                                                   \
        else if (m_argCount == 2)                                                                  \
            target2(BF2_CC_ARG(std::string, 0), BF2_CC_ARG(std::string, 1));                       \
    }                                                                                              \
    virtual void setArgFromString(int index, const std::string& value)                             \
    {                                                                                              \
        BF2_CC_CONVERT(std::string, 1)                                                             \
        BF2_CC_CONVERT(std::string, 2)                                                             \
    }                                                                                              \
    BF2_CC_NO_RETURN_AS_STRING                                                                     \
    BF2_CC_COMMON_HOOKS                                                                            \
};                                                                                                 \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                                \
}

OPENBF2_CONSOLE_METHOD_0_2_STRING_NAMED("console.alias", consoleAliasList, consoleAliasShow, consoleAliasSet,
                                        kOpenBf2ConsoleTag)
OPENBF2_CONSOLE_METHOD_0_1_STRING_NAMED("console.unalias", consoleAliasList, consoleUnalias, kOpenBf2ConsoleTag)

// [TEMP] openbf2.debug.log 0/1: one switch for every [TEMP] test log (Core/TempLog.h). Default 0; BF2_LOG_ALL=1 starts it on.
// [RETIRE-WHEN: vehicle-tickrate-verified]
BF2_CONSOLE_PROPERTY_FN_NAMED("debug.log", bool, true, ::dice::hfe::templog::enabled(),
                              ::dice::hfe::templog::setEnabled, kOpenBf2ConsoleTag)

// [TEMP] 004C: one switch per per-frame cache (Core/PerfCache.h) and the cross-check mode.
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.constants", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::Constants>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::Constants>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.nametags", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::NameTags>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::NameTags>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.markerlabels", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::MarkerLabels>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::MarkerLabels>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.markerrays", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::MarkerRays>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::MarkerRays>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.maplabels", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::MapLabels>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::MapLabels>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.vegshadow", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::VegShadow>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::VegShadow>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.hudtext", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::HudText>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::HudText>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.preload", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::Preload>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::Preload>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.pointatlas", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::PointAtlas>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::PointAtlas>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.roadinverse", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::RoadInverse>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::RoadInverse>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.lookups", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::Lookups>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::Lookups>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.labelquads", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::LabelQuads>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::LabelQuads>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.queuegroup", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::QueueGroup>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::QueueGroup>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.hudflush", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::HudFlush>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::HudFlush>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.cullcorners", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::CullCorners>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::CullCorners>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.boxcorners", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::BoxCornersKept>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::BoxCornersKept>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.shaderbits", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::ShaderBitsKept>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::ShaderBitsKept>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.labelmove", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::LabelMove>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::LabelMove>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.cullstill", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::CullStill>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::CullStill>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.nolights", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::NoLights>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::NoLights>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.textnodes", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::TextNodes>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::TextNodes>, kOpenBf2ConsoleTag)
// openbf2.debug.perfLog 1|0 - [TEMP] the general 003 performance log (Core/PerfLog003.h): 2 s rows, minute percentiles,
// thread CPU and graphics modules, written to perf003-<run>-client.log. Default 1.
BF2_CONSOLE_PROPERTY_FN_NAMED("debug.perfLog", bool, true, ::dice::hfe::perflog003::get(),
                              ::dice::hfe::perflog003::set, kOpenBf2ConsoleTag)
// openbf2.debug.perfData 0|1 - [TEMP] the 003 performance data log (Core/PerfData003.h): render passes, player state,
// objects. Default 1.
BF2_CONSOLE_PROPERTY_FN_NAMED("debug.perfData", bool, true, ::dice::hfe::perfdata003::get(),
                              ::dice::hfe::perfdata003::set, kOpenBf2ConsoleTag)
// openbf2.ragdoll.* 0/1 - [CHOSEN, not recovered] switches of the ragdoll changes
// (Animation/BoneAnimation/RagDollSettings.h): fixes = all of them, step1 = calm start, step2 = anatomy,
// then one per change. On an OpenBF2 server its openbf2.sv.ragdoll.* switches count instead
// (firstSnap stays a client switch). Values: ragDoll.openbf2*.
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.fixes", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_FIXES),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_FIXES>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.step1", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_STEP1),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_STEP1>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.step2", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_STEP2),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_STEP2>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.legNudge", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_LEG_NUDGE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_LEG_NUDGE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.firstSnap", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_FIRST_SNAP),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_FIRST_SNAP>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.deathKick", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_DEATH_KICK),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_DEATH_KICK>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.damping", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_DAMPING),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_DAMPING>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.kneeHinge", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_KNEE_HINGE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_KNEE_HINGE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.elbowLimit", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_ELBOW_LIMIT),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_ELBOW_LIMIT>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.hipLimits", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_HIP_LIMITS),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_HIP_LIMITS>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.masses", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_MASSES),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_MASSES>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.contactFriction", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_CONTACT_FRICTION),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_CONTACT_FRICTION>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.sleepFix", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_SLEEP_FIX),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_SLEEP_FIX>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.stepRescale", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_STEP_RESCALE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_STEP_RESCALE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.step3", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_STEP3),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_STEP3>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.muscle", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_MUSCLE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_MUSCLE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.neck", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_NECK),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_NECK>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.blastOnce", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_BLAST_ONCE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_BLAST_ONCE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.seatExit", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_SEAT_EXIT),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_SEAT_EXIT>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.muscleHeadOnly", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_MUSCLE_HEAD_ONLY),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_MUSCLE_HEAD_ONLY>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.speedGuard", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_SPEED_GUARD),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_SPEED_GUARD>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.birthLift", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_BIRTH_LIFT),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_BIRTH_LIFT>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.legCalm", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_LEG_CALM),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_LEG_CALM>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.birthPose", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_BIRTH_POSE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_BIRTH_POSE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.hipTight", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_HIP_TIGHT),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_HIP_TIGHT>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.legFriction", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_LEG_FRICTION),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_LEG_FRICTION>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.legRoll", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_LEG_ROLL),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_LEG_ROLL>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.worldGravity", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_WORLD_GRAVITY),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_WORLD_GRAVITY>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.settle", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_SETTLE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_SETTLE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.ownPose", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_OWN_POSE),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_OWN_POSE>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.poseFit", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_POSE_FIT),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_POSE_FIT>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("ragdoll.shoulderLimits", bool, true, ::dice::anim::ragdoll_settings::local(::dice::anim::ragdoll_settings::SW_SHOULDER_LIMITS),
                              openBf2SetRagdoll< ::dice::anim::ragdoll_settings::SW_SHOULDER_LIMITS>, kOpenBf2ConsoleTag)

// openbf2.game.frameCapMin <fps> - [CHOSEN, not recovered] the lowest default client frame cap: the cap is the
// highest of this (120 by default, 0 = no floor), the video mode's refresh rate and the tick rate (BF2Engine.cpp).
// game.lockFps still wins.
BF2_CONSOLE_PROPERTY_FN_NAMED("game.frameCapMin", int, true, frame_cap_settings::frameCapMin(),
                              frame_cap_settings::setFrameCapMin, kOpenBf2ConsoleTag)

// openbf2.audio.radioVolume <0-100> - [CHOSEN, not recovered] player scale for the radio message voice and
// filter, on top of the effects volume and the mod's messages.setVolumes value; 100 (default) = retail.
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.radioVolume", int, true, radio_volume_settings::radioVolume(),
                              radio_volume_settings::setRadioVolume, kOpenBf2ConsoleTag)

// openbf2.freecam - [CHOSEN, not recovered] the admin free camera on or off, while dead. An
// OpenBF2 server allows it for the names in openbf2.sv.adminFreecam (Game/GameLogic/AdminFreeCamera.h).
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(freecam, admin_freecam::consoleToggle, true, kOpenBf2ConsoleTag)

// openbf2.thirdperson - [CHOSEN, not recovered] toggles the admin third-person camera on foot. An OpenBF2
// server allows it for the names in openbf2.sv.adminThirdPerson (Game/GameLogic/AdminThirdPerson.h).
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(thirdperson, admin_third_person::consoleToggle, true,
                                   kOpenBf2ConsoleTag)

// openbf2.hud.killfeed.testlines [1-4] - [CHOSEN, not recovered] sample kill feed lines on your own HUD.
// openbf2.hud.killfeed.reloadlexicon - [CHOSEN, not recovered] reads the lexicon files again.
namespace {
void killfeedConsoleLine(const std::string& line)
{
    if (::dice::hfe::io::mainConsole) ::dice::hfe::io::mainConsole->output(line + "\n");
}
void killfeedTestLines() { killfeedConsoleLine(::dice::hfe::hud::showKillfeedTestPage(1)); }
void killfeedTestLinesPage(const std::string& page)
{
    killfeedConsoleLine(::dice::hfe::hud::showKillfeedTestPage(std::atoi(page.c_str())));
}
void killfeedReloadLexicon()
{
    std::string report;
    ::dice::hfe::reloadLocalization(report);
    killfeedConsoleLine(report);
}
} // anonymous namespace
OPENBF2_CONSOLE_METHOD_0_1_STRING_NAMED("hud.killfeed.testlines", killfeedTestLines, killfeedTestLinesPage,
                                        kOpenBf2ConsoleTag)
OPENBF2_CONSOLE_METHOD_0_NAMED("hud.killfeed.reloadlexicon", killfeedReloadLexicon, kOpenBf2ConsoleTag)
// openbf2.callout.*, openbf2.audio.ownSpotCleanVoice, openbf2.audio.ownRequestCleanVoice, openbf2.spot.* - [CHOSEN, not recovered] your own
// callout switches (Game/Objects/CalloutSettings.h, Menu/GrenadeSpotSettings.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("callout.reload", bool, true, callout_settings::settings().reload,
                              callout_settings::setReload, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("callout.reloadLaunchers", bool, true, callout_settings::settings().reloadLaunchers,
                              callout_settings::setReloadLaunchers, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("callout.reloadMinInterval", int, true, callout_settings::settings().reloadMinSeconds,
                              callout_settings::setReloadMinSeconds, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("callout.packOnlyWhenEmpty", bool, true, callout_settings::settings().packOnlyWhenEmpty,
                              callout_settings::setPackOnlyWhenEmpty, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("callout.recharging", bool, true, callout_settings::settings().recharging,
                              callout_settings::setRecharging, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.ownSpotCleanVoice", bool, true, callout_settings::settings().ownSpotCleanVoice,
                              callout_settings::setOwnSpotCleanVoice, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("audio.ownRequestCleanVoice", bool, true, callout_settings::settings().ownRequestCleanVoice,
                              callout_settings::setOwnRequestCleanVoice, kOpenBf2ConsoleTag)
// [CHOSEN, not recovered] openbf2.sv.tickrate.fixes (Core/TickWindowSettings.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.tickrate.fixes", bool, true, tick_window_settings::fixes(),
                              tick_window_settings::setFixes, kOpenBf2ConsoleTag)
// [CHOSEN, not recovered] openbf2.sv.vehicleAbility.tickScale (Core/VehicleAbilitySettings.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.vehicleAbility.tickScale", bool, true, vehicle_ability_settings::tickScale(),
                              vehicle_ability_settings::setTickScale, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("spot.grenade", bool, true, grenade_spot_settings::grenade(),
                              grenade_spot_settings::setGrenade, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("spot.ownGrenade", bool, true, grenade_spot_settings::ownGrenade(),
                              grenade_spot_settings::setOwnGrenade, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("spot.grenadeLaunchers", bool, true, grenade_spot_settings::grenadeLaunchers(),
                              grenade_spot_settings::setGrenadeLaunchers, kOpenBf2ConsoleTag)

// openbf2.spot.grenadeRange <m> - [CHOSEN, not recovered] the comm rose spots a live grenade only within this
// many metres; default 20 (Menu/GrenadeSpotSettings.h).
BF2_CONSOLE_PROPERTY_FN_NAMED("spot.grenadeRange", int, true, grenade_spot_settings::grenadeRange(),
                              grenade_spot_settings::setGrenadeRange, kOpenBf2ConsoleTag)

// openbf2.input.rawMouse <0|1> - [CHOSEN, not recovered] alias of openbf2.rawMouse (the same GSRawMouse switch), the
// name the client menu stores in openbf2-clientsettings.con.
BF2_CONSOLE_PROPERTY_FN_NAMED("input.rawMouse", bool, true, rawMouseWanted(), setRawMouseWanted, kOpenBf2ConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2ConsoleObjects()
{
    return consoleBindingList(kOpenBf2ConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
