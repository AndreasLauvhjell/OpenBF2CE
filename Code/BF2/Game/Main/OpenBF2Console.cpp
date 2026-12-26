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
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.pointshadows", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::PointShadows>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::PointShadows>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.oldlamps", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::OldLamps>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::OldLamps>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.oldshadows", bool, true,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::OldShadows>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::OldShadows>, kOpenBf2ConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("perf.cache.terrainlayers", bool, false,
                              ::dice::hfe::perfcache::get<::dice::hfe::perfcache::TerrainLayers>(),
                              ::dice::hfe::perfcache::set<::dice::hfe::perfcache::TerrainLayers>, kOpenBf2ConsoleTag)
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
BF2_MT_CONSOLE("mt.lensSerial", LensSerial)
BF2_MT_CONSOLE("mt.lensRing", LensRing)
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
BF2_MT_CONSOLE("mt.unbuiltBones", UnbuiltBones)
BF2_MT_CONSOLE("mt.lightRetire", LightRetire)
BF2_MT_CONSOLE("mt.shaderTableLock", ShaderTableLock)
BF2_MT_CONSOLE("mt.drawContexts", DrawContexts)
BF2_MT_CONSOLE("mt.collisionPoseOwner", CollisionPoseOwner)
BF2_MT_CONSOLE("mt.decalsEarly", DecalsEarly)

// [CHOSEN, not recovered] openbf2.input.spreadMouseTicks <0|1> (IO/Input/MouseTickScale.h). Default 1.
BF2_CONSOLE_PROPERTY_FN_NAMED("input.spreadMouseTicks", bool, true, ::dice::hfe::io::mousetick::spreadMouseTicks(),
                              ::dice::hfe::io::mousetick::setSpreadMouseTicks, kOpenBf2ConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2ConsoleObjects()
{
    return consoleBindingList(kOpenBf2ConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
