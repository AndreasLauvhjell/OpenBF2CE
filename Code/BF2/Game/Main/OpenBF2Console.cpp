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
//   - Dedicated-server image only. The whole binding compiles out of the client and editor, so a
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
// Client image: the same object carries the client-side kill feed settings (openbf2.hud.killfeed.*, see the
// client block at the end of this file). They change only how the local HUD shows a kill.

#include "../../Core/ConsoleObjectMacro.h"
#include "../GameServer/KillfeedPolicy.h"   // [CHOSEN, not recovered] openbf2.sv.killfeed.*
#include "KillfeedSettings.h"           // [CHOSEN, not recovered] openbf2.hud.killfeed*

#if DEDICATED

// All STL and engine headers are included before <windows.h> so its min/max macros cannot break them.
#include "../../IO/Console/Console.h"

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

} // anonymous namespace

BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_METHOD_1_RET_ACTIVE(addModDll, openBf2AddModDll, std::string, true,
                                std::string, kOpenBf2ConsoleTag)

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
BF2_CONSOLE_PROPERTY_FN_NAMED("sv.killfeed.distance.maxrange.longkill", int, true,
                              killfeed_policy::killfeedPolicy().maxRange[2],
                              killfeed_policy::setKillfeedMaxRangeLongkill, kOpenBf2ConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2ConsoleObjects()
{
    return consoleBindingList(kOpenBf2ConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // DEDICATED

#if !DEDICATED

#include "../../IO/Console/Console.h"   // io::mainConsole (the test lines report there)
#include "KillfeedCommands.h"           // openbf2.hud.killfeed.testlines / reloadlexicon
#include <cstdlib>

namespace dice {
namespace hfe {

namespace {

const char* const kOpenBf2ConsoleTag = "openbf2.console";

} // anonymous namespace

// Client bindings. Access 1, so the typed in-game console can use them.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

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

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2ConsoleObjects()
{
    return consoleBindingList(kOpenBf2ConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED

