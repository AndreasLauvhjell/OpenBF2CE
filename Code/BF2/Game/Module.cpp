// One translation unit owns this original console list; registration follows ELF instance addresses.
// ModuleGame's shared and client-only console bindings.
// The existing internal menu.swiffHost key names the complete original list;
// literal binding arguments retain that key and all other tags resolve to it.
#include "../Core/ConsoleObjectMacro.h"
#include "GameServer/ServerSettings.h"
#include "IGame.h"
#include "IGameServer.h"
#include <algorithm>
#include <string>

namespace dice {
namespace hfe {

extern IGame*             game;              // ds:dice::hfe::game
extern const unsigned int IID_IGameClient;   // Core/Globals.cpp

// BF2.exe parser 0x4346CC / writer 0x434651; dedicated PE 0x410250 / 0x4101BE;
// ELF 0x85704C0 / 0x8570430. Unknown or unextractable tokens select CTNumTypes.
std::istream& operator>>(std::istream& in, ConnectionType& type)
{
    std::string name;
    in >> name;
    type = CTNumTypes;
    if (name == "CTConnecting") type = CTConnecting;
    else if (name == "CTModem28Kbps") type = CTModem28Kbps;
    else if (name == "CTModem56Kbps") type = CTModem56Kbps;
    else if (name == "CTCable128Kbps") type = CTCable128Kbps;
    else if (name == "CTCable256Kbps") type = CTCable256Kbps;
    else if (name == "CTLanT1") type = CTLanT1;
    return in;
}

// BF2.exe 0x00434651.
std::ostream& operator<<(std::ostream& out, ConnectionType type)
{
    switch (type)
    {
    case CTConnecting: out << "CTConnecting"; break;
    case CTModem28Kbps: out << "CTModem28Kbps"; break;
    case CTModem56Kbps: out << "CTModem56Kbps"; break;
    case CTCable128Kbps: out << "CTCable128Kbps"; break;
    case CTCable256Kbps: out << "CTCable256Kbps"; break;
    case CTLanT1: out << "CTLanT1"; break;
    default: out << "CTNumTypes"; break;
    }
    return out;
}

namespace {

// Stands in for the original's file-scope list (ELF 0x8B1704C). ModuleGame::init registers it.
const char* const kSvConsoleTag = "menu.swiffHost";

// Resolves server settings before a game exists or for a server game. A game
// exposing IGameClient makes these bindings inactive by returning null.
// BF2.exe 0x00429DDF.
ServerSettings* svReceiver()
{
    if (game != 0 && game->queryInterface(IID_IGameClient) != 0)
        return 0;                        // client arm - dead on a dedicated server
    return serverSettings;               // ds:0x8AAB7A0
}

// the free-function targets, one per binding whose shape needs an expression

// sv.load's executor (PE 0x4CE9C0, 88 B) accepts argc 0 only, sets m_hasReturnValue and returns
// ServerSettings::load()'s bool. Re-running serversettings.con at run time is retail behaviour.
bool svLoad()
{
    return svReceiver()->load();
}

// sv.save's executor (PE 0x4CEAB0) is the same three-line shape, over ServerSettings::save() -
// which answers whether the whole script reached the file.
bool svSave()
{
    return svReceiver()->save();
}

// The SET target the macro calls with the parsed int. The status-string return travels back as the
// console's reply (empty = success) - see BF2_CONSOLE_GETSET_1's header note.
std::string svMaxPlayersSet(int value)
{
    return svReceiver()->setMaxPlayers(value);
}

// The other three status-string members. Each surfaces its refusal text as the console reply, and
// each GET reads the RAW field rather than the accessor - notably sv.password, whose getter would
// blank the value on a ranked server while the console binding shows what was configured.
std::string svPasswordSet(const std::string& value)
{
    return svReceiver()->setPassword(value);
}

std::string svServerPortSet(int value)
{
    return svReceiver()->setServerPort(value);
}

std::string svNumReservedSlotsSet(int value)
{
    return svReceiver()->setNumReservedSlots(value);
}

// Stores the requested player count unchanged, as retail does; the getter applies the ranked
// override.
void svNumPlayersNeededToStartSet(int value)
{
    svReceiver()->m_playersNeededToStart = value;
}

// sv.internet's generated class has the same status-returning argc-0/1 method shape as
// sv.maxPlayers. SET calls the real setter (and therefore surfaces its refusal string); GET reads
// the raw field rather than routing through another accessor.
std::string svInternetSet(bool value)
{
    return svReceiver()->setInternet(value);
}

// sv.punkBuster is intentionally asymmetric: SET writes the stored setting directly, while GET
// calls getSvPunkBuster(), whose result also incorporates sv.internet and sv.ranked.
void svPunkBusterSet(bool value)
{
    svReceiver()->m_punkBuster = value;
}

// The console exposes noVehicles as float and converts nonzero to true.
// Setter errors are discarded, so a refused change produces no console reply.
void svNoVehiclesSet(float value)
{
    svReceiver()->setNoVehicles(value != 0.0f);   // status string constructed and discarded
}

} // namespace

// These console bindings snapshot the argument, clear the reply flag, then
// resolve the receiver so queryInterface cannot alter the chosen value.
// BF2_SV_FIELD_AS also permits a metadata spelling distinct from the C++ type.
#define BF2_SV_FIELD_AS(fnName, T, spelling, member)                                 \
namespace {                                                                          \
class BF2_CC_NAME : public ConsoleObjectBaseImpl                                     \
{                                                                                    \
    BF2_CC_HEAD(fnName, 1, 0, 1, spelling, true)                                     \
        m_argTypes[0] = spelling;                                                    \
    BF2_CC_TAIL(1, kSvConsoleTag)                                                    \
    virtual bool isObjectActive() const { return svReceiver() != 0; }                \
    virtual void executeObjectMethod()                                               \
    {                                                                                \
        if (m_argCount == 1)                                                         \
        {                                                                            \
            const T value = BF2_CC_ARG(T, 0);                                        \
            m_hasReturnValue = false;                                                \
            svReceiver()->member = value;                                            \
        }                                                                            \
        else if (m_argCount == 0)                                                    \
        {                                                                            \
            m_hasReturnValue = true;                                                 \
            m_returnValue = svReceiver()->member;                                    \
        }                                                                            \
    }                                                                                \
    virtual void setArgFromString(int index, const std::string& value)               \
    { BF2_CC_CONVERT(T, 1) }                                                         \
    BF2_CC_RETURN_AS_STRING                                                          \
    BF2_CC_COMMON_HOOKS                                                              \
private:                                                                             \
    T m_returnValue;                                                                 \
};                                                                                   \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                  \
}

#define BF2_SV_FIELD(fnName, T, member)  BF2_SV_FIELD_AS(fnName, T, #T, member)

// GET reads the field raw; SET goes through a ServerSettings method (which is where the mirrors,
// dirty flags and clamps live). The snapshot is taken before the setter's own side effects.
#define BF2_SV_SETTER(fnName, T, member, setter)                                     \
namespace {                                                                          \
class BF2_CC_NAME : public ConsoleObjectBaseImpl                                     \
{                                                                                    \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, true)                                           \
        m_argTypes[0] = #T;                                                          \
    BF2_CC_TAIL(1, kSvConsoleTag)                                                    \
    virtual bool isObjectActive() const { return svReceiver() != 0; }                \
    virtual void executeObjectMethod()                                               \
    {                                                                                \
        if (m_argCount == 1)                                                         \
        {                                                                            \
            const T value = BF2_CC_ARG(T, 0);                                        \
            m_hasReturnValue = false;                                                \
            svReceiver()->setter(value);                                             \
        }                                                                            \
        else if (m_argCount == 0)                                                    \
        {                                                                            \
            m_hasReturnValue = true;                                                 \
            m_returnValue = svReceiver()->member;                                    \
        }                                                                            \
    }                                                                                \
    virtual void setArgFromString(int index, const std::string& value)               \
    { BF2_CC_CONVERT(T, 1) }                                                         \
    BF2_CC_RETURN_AS_STRING                                                          \
    BF2_CC_COMMON_HOOKS                                                              \
private:                                                                             \
    T m_returnValue;                                                                 \
};                                                                                   \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                  \
}

// The mirror image: GET goes through an accessor (all of these carry a ranked override, so the
// console reports the effective value), SET writes the field raw and is therefore ignored while
// ranked rather than refused.
#define BF2_SV_GETTER(fnName, T, getter, member)                                     \
namespace {                                                                          \
class BF2_CC_NAME : public ConsoleObjectBaseImpl                                     \
{                                                                                    \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, true)                                           \
        m_argTypes[0] = #T;                                                          \
    BF2_CC_TAIL(1, kSvConsoleTag)                                                    \
    virtual bool isObjectActive() const { return svReceiver() != 0; }                \
    virtual void executeObjectMethod()                                               \
    {                                                                                \
        if (m_argCount == 1)                                                         \
        {                                                                            \
            const T value = BF2_CC_ARG(T, 0);                                        \
            m_hasReturnValue = false;                                                \
            svReceiver()->member = value;                                            \
        }                                                                            \
        else if (m_argCount == 0)                                                    \
        {                                                                            \
            m_hasReturnValue = true;                                                 \
            m_returnValue = svReceiver()->getter();                                  \
        }                                                                            \
    }                                                                                \
    virtual void setArgFromString(int index, const std::string& value)               \
    { BF2_CC_CONVERT(T, 1) }                                                         \
    BF2_CC_RETURN_AS_STRING                                                          \
    BF2_CC_COMMON_HOOKS                                                              \
private:                                                                             \
    T m_returnValue;                                                                 \
};                                                                                   \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                  \
}

// Integer clamp inside THE binding - there is no setter for these five. The executor's exact shape
// is `if (v < lo) { f = lo; return; } t = hi; if (v <= hi) t = v; f = t;`, and the receiver is
// resolved before the range test, so the branch order below is the shipped one.
#define BF2_SV_CLAMPED(fnName, T, member, lo, hi)                                    \
namespace {                                                                          \
class BF2_CC_NAME : public ConsoleObjectBaseImpl                                     \
{                                                                                    \
    BF2_CC_HEAD(fnName, 1, 0, 1, #T, true)                                           \
        m_argTypes[0] = #T;                                                          \
    BF2_CC_TAIL(1, kSvConsoleTag)                                                    \
    virtual bool isObjectActive() const { return svReceiver() != 0; }                \
    virtual void executeObjectMethod()                                               \
    {                                                                                \
        if (m_argCount == 1)                                                         \
        {                                                                            \
            const T value = BF2_CC_ARG(T, 0);                                        \
            m_hasReturnValue = false;                                                \
            ServerSettings* receiver = svReceiver();                                 \
            if (value < (lo))                                                        \
                receiver->member = (lo);                                             \
            else                                                                     \
                receiver->member = (value <= (hi)) ? value : (hi);                   \
        }                                                                            \
        else if (m_argCount == 0)                                                    \
        {                                                                            \
            m_hasReturnValue = true;                                                 \
            m_returnValue = svReceiver()->member;                                    \
        }                                                                            \
    }                                                                                \
    virtual void setArgFromString(int index, const std::string& value)               \
    { BF2_CC_CONVERT(T, 1) }                                                         \
    BF2_CC_RETURN_AS_STRING                                                          \
    BF2_CC_COMMON_HOOKS                                                              \
private:                                                                             \
    T m_returnValue;                                                                 \
};                                                                                   \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                  \
}

// Clamps coop floats with NaN mapping to the lower bound. Preserve the min/max argument order.
#define BF2_SV_GETTER_CLAMPF(fnName, getter, member, lo, hi)                         \
namespace {                                                                          \
class BF2_CC_NAME : public ConsoleObjectBaseImpl                                     \
{                                                                                    \
    BF2_CC_HEAD(fnName, 1, 0, 1, "float", true)                                      \
        m_argTypes[0] = "float";                                                     \
    BF2_CC_TAIL(1, kSvConsoleTag)                                                    \
    virtual bool isObjectActive() const { return svReceiver() != 0; }                \
    virtual void executeObjectMethod()                                               \
    {                                                                                \
        if (m_argCount == 1)                                                         \
        {                                                                            \
            const float value = BF2_CC_ARG(float, 0);                                \
            m_hasReturnValue = false;                                                \
            ServerSettings* receiver = svReceiver();                                 \
            receiver->member = std::max((lo), std::min(value, (hi)));                \
        }                                                                            \
        else if (m_argCount == 0)                                                    \
        {                                                                            \
            m_hasReturnValue = true;                                                 \
            m_returnValue = svReceiver()->getter();                                  \
        }                                                                            \
    }                                                                                \
    virtual void setArgFromString(int index, const std::string& value)               \
    { BF2_CC_CONVERT(float, 1) }                                                     \
    BF2_CC_RETURN_AS_STRING                                                          \
    BF2_CC_COMMON_HOOKS                                                              \
private:                                                                             \
    float m_returnValue;                                                             \
};                                                                                   \
static BF2_CC_NAME BF2_CC_INSTANCE;                                                  \
}

// access 1. bf2_w32ded.exe init slot 0x82AC70 -> 0x7611C0; ELF 0x87B2299 executes before the registrations
// below. The ELF dispatcher at 0x87ABCF4 proves that order. Registration order below is the PE
// initializer table's (VA, not file offsets), slot by slot from 0x82AC74 to 0x82AD8C.


// Internet-server connection-type ceiling; the LAN path ignores it.
// BF2.exe 0x42A573 converts even when extraction fails; 0x42A5C0 snapshots the
// argument before resolving svReceiver. The stored field retains its integer layout.
namespace {
class ConsoleClassMaxConnectionType : public ConsoleObjectBaseImpl
{
public:
    ConsoleClassMaxConnectionType()
    {
        m_objectName = consoleDefaultName();
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_functionName = "maxConnectionType";
        m_type = 1;
        m_minNoArgs = 0;
        m_maxNoArgs = 1;
        m_returnType = "ConnectionType";
        m_hasReturnValue = false;
        m_isDynamic = true;
        m_argTypes[0] = "ConnectionType";
    BF2_CC_TAIL(1, kSvConsoleTag)
    bool isObjectActive() const { return svReceiver() != 0; }
    void executeObjectMethod()
    {
        if (m_argCount == 1)
        {
            const ConnectionType value = BF2_CC_ARG(ConnectionType, 0);
            m_hasReturnValue = false;
            svReceiver()->m_maxConnectionType = value;
        }
        else if (m_argCount == 0)
        {
            m_hasReturnValue = true;
            m_returnValue = static_cast<ConnectionType>(svReceiver()->m_maxConnectionType);
        }
    }
    void setArgFromString(int index, const std::string& value)
    {
        if (index == 1)
        {
            static ConnectionType type;
            std::istringstream in(value);
            in >> type;
            m_args[0] = reinterpret_cast<std::string*>(&type);
        }
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    ConnectionType m_returnValue;
};
}


// access 2 begins only here: PE slot 0x82AD90 -> 0x761AC0, ELF 0x87ACFCB. Two bindings, then the
// table moves on to `maplist` at 0x82AD9C.


// Compatibility accessor: aliases the entire ModuleGame list, as do every
// other *ConsoleObjects accessor in this TU. Register moduleGameConsoleObjects
// once; registering two aliases would duplicate every binding.
ConsoleObjectList& serverSettingsConsoleObjects()
{
    return consoleBindingList(kSvConsoleTag);
}

} // namespace hfe
} // namespace dice


// Client console bindings for renderer.listScreenModes and renderer.screenMode.
// The renderer DLL registers additional commands under the same console object.
// The dedicated image registers the same commands with an always-inactive receiver.

#include "../Core/BuildConfig.h"

#include "../Core/ConsoleObjectMacro.h"
#include "Main/BF2ClientSeams.h"             // dice::hfe::BF2Render and g_bf2Render (ds:0x9A5580)
#include "../Menu/HudCanvasAnchor.h"      // openbf2.hud.chatWidth [CHOSEN, not recovered]
#if !DEDICATED
#include "../IO/Console/Console.h"            // io::mainConsole: openbf2.weapon.preset
#include "Main/BF2FreeAim.h"                  // [CHOSEN, not recovered] (openbf2.)renderer.freeAim*
#endif

#include <string>

namespace dice {
namespace hfe {

namespace {

// The shared ModuleGame list retains this internal key for all its bindings.
const char* const kBF2RenderConsoleTag = "menu.swiffHost";

// ConsoleClass607's target, read from the BF2.exe executor 0x428CFB: `if (argCount == 0)
// { hasReturnValue = 0; g_bf2Render->+0x24(); }`. The receiver is NOT re-tested there - the
// null case is isObjectActive's (0x428D87, `g_bf2Render != 0`), upstream, exactly as below.
void rendererListScreenModes()
{
#if DEDICATED
    // ELF 0x087B716D loads the vptr at address zero, then calls +0x28. Normal dispatch
    // cannot reach this: isActive() is false. A modern compiler may trap on this null call.
    static_cast<BF2Render*>(0)->listScreenModes();
#else
    ::dice::hfe::g_bf2Render->listScreenModes();                    // +0x24
#endif
}

#if !DEDICATED
// [CHOSEN, not recovered] Get and set functions for one free aim live value.
#define BF2_FREEAIM_TUNING(T, member)                                                              \
    T freeAimGet##member() { return ::dice::hfe::freeaim::tuning().member; }                       \
    void freeAimSet##member(T value) { ::dice::hfe::freeaim::tuning().member = value; }
BF2_FREEAIM_TUNING(int, Ads)
BF2_FREEAIM_TUNING(float, AdsYaw)
BF2_FREEAIM_TUNING(float, AdsPitch)
BF2_FREEAIM_TUNING(float, AdsShare)
BF2_FREEAIM_TUNING(float, AdsMinFov)
BF2_FREEAIM_TUNING(float, AdsZoomTime)
BF2_FREEAIM_TUNING(float, SwayOnWeapon)
BF2_FREEAIM_TUNING(float, RecoilOnWeapon)
BF2_FREEAIM_TUNING(float, AdsSwayOnWeapon)
BF2_FREEAIM_TUNING(float, AdsRecoilOnWeapon)
BF2_FREEAIM_TUNING(float, RecoilCounter)
BF2_FREEAIM_TUNING(int, Bipod)
BF2_FREEAIM_TUNING(float, AdsRecoilLimit)
BF2_FREEAIM_TUNING(float, YawLimit)
BF2_FREEAIM_TUNING(float, PitchLimit)
BF2_FREEAIM_TUNING(float, CameraShare)
BF2_FREEAIM_TUNING(int, Shape)
BF2_FREEAIM_TUNING(float, ZoomTime)
BF2_FREEAIM_TUNING(float, SprintTime)
BF2_FREEAIM_TUNING(int, SprintCenter)
BF2_FREEAIM_TUNING(int, Rose)
BF2_FREEAIM_TUNING(int, HitIndicator)
BF2_FREEAIM_TUNING(int, HideSights)
// [CHOSEN, not recovered] openbf2.weapon.preset still|truefreeaim|default: the client part of the weapon
// handling presets (the server part is openbf2.sv.weapon.preset). It switches free aim on and fills the
// values a weapon did not set; a single command typed afterwards changes one value.
std::string weaponPresetGet() { return ::dice::hfe::freeaim::presetName(); }
void weaponPresetSet(const std::string& name)
{
    if (!::dice::hfe::freeaim::setPreset(name) && io::mainConsole)
        io::mainConsole->output("openbf2.weapon.preset: still, truefreeaim or default");
}

#undef BF2_FREEAIM_TUNING
#endif

#if DEDICATED
// ELF 0x087B76C4 / 0x087B76A0 likewise dereference zero (slots +0x2C/+0x30).
// Both are unreachable through the inactive console gate; compilers may emit a trap.
int rendererScreenMode() { return static_cast<BF2Render*>(0)->getDisplayModeIndex(); }
void rendererSetScreenMode(int index) { static_cast<BF2Render*>(0)->setDisplayMode(index); }
#endif

} // namespace

// SetConsoleClassDefaults("renderer", 2, 0) - BF2.exe 0x84381D, ELF 0x87B2573.

// Builds the renderer's mode list when a renderer exists. The original listing
// output is compiled out, so this zero-argument command prints nothing.
#if DEDICATED

#else


#endif

// Compatibility alias of moduleGameConsoleObjects; do not register separately.
ConsoleObjectList& bf2RenderConsoleObjects()
{
    return consoleBindingList(kBF2RenderConsoleTag);
}

} // namespace hfe
} // namespace dice


// The maplist console object: append, list and currentMap. Entry insertion still obeys
// MapList's validation and modifiable rules; the read commands serve the rotation text and
// selection that level scripts and server tooling consume. [CHOSEN] Binding file placement;
// access level is end-user.

#include "../Core/ConsoleObjectMacro.h"
#include "MapList.h"
#include <string>

namespace dice {
namespace hfe {

namespace {

// Stands in for the original's file-scope list, the way kSvConsoleTag does for sv.
const char* const kMapListConsoleTag = "menu.swiffHost";

// Appends only while the map list is modifiable; isObjectActive enforces this
// precondition. The receiver is not null-checked and the override flag stays false.
bool mapListAppend(const std::string& name, const std::string& gameMode, int mapSize)
{
    return MapList::consoleWriteAccess()->appendEntry(name, gameMode, mapSize, false);
}

// maplist.list - the rotation as console text (ELF ConsoleClass761::executeObjectMethod at
// 0xa91d4b calls formatListForConsole(false)).
std::string mapListList()
{
    return MapList::consoleReadAccess()->formatListForConsole(false);
}

// maplist.currentMap - the selected rotation index, or -1 for none (ELF getCurrentMap 0x4173f0).
int mapListCurrentMap()
{
    return MapList::consoleReadAccess()->getCurrentMap();
}

// maplist.load - reloads the configured rotation script; false when no config path is set.
bool mapListLoad()
{
    return MapList::consoleWriteAccess()->load(false);
}

// maplist.save - writes the rotation back through the configuration stream.
bool mapListSave()
{
    return MapList::consoleReadAccess()->save();
}

// maplist.mapCount - number of entries in the rotation.
int mapListMapCount()
{
    return MapList::consoleReadAccess()->getMapCount();
}

// maplist.clear - empties the rotation and resets the selection to none.
bool mapListClear()
{
    return MapList::consoleWriteAccess()->clear(false);
}

// maplist.remove - drops one entry by index; the console result is 1 on success, 0 otherwise.
int mapListRemove(int idx)
{
    return MapList::consoleWriteAccess()->removeEntry(idx, false) ? 1 : 0;
}

// maplist.insert - inserts before an existing index; the map size defaults to zero.
bool mapListInsert(int idx, const std::string& name, const std::string& gameMode, int mapSize)
{
    return MapList::consoleWriteAccess()->insertEntry(idx, name, gameMode, mapSize, false);
}

// maplist.configFile - the rotation filename, read or replaced on the live list.
const std::string& mapListGetConfigFile()
{
    return MapList::consoleReadAccess()->m_configFile;
}

void mapListSetConfigFile(const std::string& path)
{
    MapList::consoleReadAccess()->m_configFile = path;
}

} // namespace

// SetConsoleClassDefaults("maplist", 1, 0) - see the header block for where both values are read.

// Compatibility alias of moduleGameConsoleObjects; do not register separately.
ConsoleObjectList& mapListConsoleObjects()
{
    return consoleBindingList(kMapListConsoleTag);
}

} // namespace hfe
} // namespace dice

// Registration order follows the original ELF list instances.
namespace dice { namespace hfe {


} } // namespace dice::hfe

// Console bindings from the attested Game/Module.cpp TU (ELF anonymous namespace key).
#include "../Core/ConsoleObjectMacro.h"
#include "IGame.h"
#include "Python/PythonHost.h"
#include <string>

namespace dice { namespace hfe {
namespace { const char* const kModuleGameConsoleTag = "menu.swiffHost"; }

// BF2.exe defaults 0x84376F; constructors 0x428884/0x428A0F/0x428B84,
// parsers 0x428962/0x428AA8/0x428C0F, executors 0x428915/0x428B2F/0x428C5C.
// Dedicated PE defaults 0x761000; constructors 0x4CCDE0/0x4CD040/0x4CD270,
// parsers 0x4CCF80/0x4CD170/0x4CD360, executors 0x4CCF10/0x4CD210/0x4CD3C0.
// Both images dispatch directly through game; their shared gate tests only that pointer.


namespace {
// The executor copies the name before passing it by reference to the game.
void squadChangeSquadName(std::string name, bool flag)
{
    ::dice::hfe::game->changeSquadName(name, flag);
}
} // namespace

// BF2.exe defaults 0x84385D, constructor 0x428EA2, executor 0x429004 and
// converter 0x429A14; dedicated PE 0x4CD740/0x4CD9E0/0x4CE520.
// Every accepted arity passes nine strings by value, padding omitted arguments empty.


namespace {
class PythonSendCommandConsole : public ConsoleObjectBaseImpl
{
public:
    PythonSendCommandConsole()
    {
        m_objectName = consoleDefaultName();
        m_functionName = "sendCommand";
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_type = 0;
        m_minNoArgs = 1;
        m_maxNoArgs = 9;
        m_returnType = "bool";
        m_hasReturnValue = false;
        m_isDynamic = true;
        for (int i = 0; i < 9; ++i)
        {
            m_argTypes[i] = "std::string";
            m_argNeedsConversion[i] = 0;
        }
        consoleBindingList(kModuleGameConsoleTag).push_back(this);
    }
    bool isObjectActive() const { return python::pythonHost() != 0; }
    void executeObjectMethod()
    {
        if (m_argCount < 1 || m_argCount > 9)
            return;
        std::string args[9];
        for (int i = 0; i < m_argCount; ++i)
            args[i] = BF2_CC_ARG(std::string, i);
        m_hasReturnValue = true;
        // ELF 0x087B919E..0x087B9248 copies all nine parameters before selecting the host.
        std::string parameter8(args[8]);
        std::string parameter7(args[7]);
        std::string parameter6(args[6]);
        std::string parameter5(args[5]);
        std::string parameter4(args[4]);
        std::string parameter3(args[3]);
        std::string parameter2(args[2]);
        std::string parameter1(args[1]);
        std::string parameter0(args[0]);
        auto* host = python::pythonHost();
        m_returnValue = host->consoleSendCommand(
            std::move(parameter0), std::move(parameter1), std::move(parameter2),
            std::move(parameter3), std::move(parameter4), std::move(parameter5),
            std::move(parameter6), std::move(parameter7), std::move(parameter8));
    }
    void setArgFromString(int index, const std::string& value)
    {
        BF2_CC_CONVERT(std::string, 1)
        BF2_CC_CONVERT(std::string, 2)
        BF2_CC_CONVERT(std::string, 3)
        BF2_CC_CONVERT(std::string, 4)
        BF2_CC_CONVERT(std::string, 5)
        BF2_CC_CONVERT(std::string, 6)
        BF2_CC_CONVERT(std::string, 7)
        BF2_CC_CONVERT(std::string, 8)
        BF2_CC_CONVERT(std::string, 9)
    }
    BF2_CC_RETURN_AS_STRING
    BF2_CC_COMMON_HOOKS
private:
    bool m_returnValue;
};

} // namespace

// ModuleGame owns these bindings in both images (BF2.exe list 0x98913C).
ConsoleObjectList& moduleGameConsoleObjects()
{
    return consoleBindingList(kModuleGameConsoleTag);
}


} }

// [CHOSEN] Console adapters for the menu host methods.
#include "../Core/BuildConfig.h"
#if !DEDICATED
#include "../Menu/ISwiffHost.h"
#include "../Core/ConsoleObjectMacro.h"
#include "Main/BF2ClientSeams.h"

namespace dice { namespace hfe {
namespace { namespace swiff_host_console {
ConsoleObjects::ConsoleObjectList& bindingStorage()
{
    return consoleBindingList("menu.swiffHost");
}

// Every row is a non-dynamic void method with a fixed arity; the constructors store the same fields
// in the same order (4111CB and its siblings) and append before the argument metadata.
class SwiffHostConsoleBinding : public ConsoleObjectBaseImpl {
protected:
    SwiffHostConsoleBinding(const char* function, int arity)
    {
        m_objectName = consoleDefaultName();
        m_functionName = function;
        m_isDynamic = false;
        m_type = 0;
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_minNoArgs = arity;
        m_maxNoArgs = arity;
        m_returnType = "void";
        m_hasReturnValue = false;
        bindingStorage().push_back(this);
    }
    void argument(int index, const char* type)
    {
        m_argTypes[index] = type;
    }
    void conversionFlags(int arity)
    {
        for (int i = 0; i < arity; ++i)
            m_argNeedsConversion[i] = std::string(m_argTypes[i]) == "std::string" ? 0 : -1;
    }
public:
    bool isObjectActive() const override { return g_swiffHost != nullptr; }
    std::string getReturnValueAsString() const override { return std::string(); }
    std::string getObjectDeltaAsString() const override { return "No Delta"; }
    bool objectHasRange() const override { return false; }
    std::pair<const void*, const void*> getObjectRange() const override
    { return std::pair<const void*, const void*>(nullptr, nullptr); }
    std::pair<std::string, std::string> getObjectRangeAsString() const override
    { return std::pair<std::string, std::string>(); }
    void checkObjectRange(bool) override {} //586B53 RET4
    bool objectHasBundledType() const override { return false; }
    std::string getObjectTypeDescription() const override { return ""; }
};

// ranks.con: `swiffHost.addRank <id> <a> <b> <c> RANK_<id>`. The executor reads the four ints in
// order, copies the name, clears the return flag and calls +0x29C with the copy by reference.
class AddRankBinding : public SwiffHostConsoleBinding {
public:
    AddRankBinding() : SwiffHostConsoleBinding("addRank", 5)
    {
        argument(0, "int"); argument(1, "int"); argument(2, "int"); argument(3, "int");
        argument(4, "std::string");
        conversionFlags(5);
    }
    void executeObjectMethod() override
    {
        if (m_argCount != 5) return;
        const int id = BF2_CC_ARG(int, 0);
        const int a = BF2_CC_ARG(int, 1);
        const int b = BF2_CC_ARG(int, 2);
        const int c = BF2_CC_ARG(int, 3);
        const std::string name(*m_args[4]);
        m_hasReturnValue = false;
        static_cast<ui::ISwiffHost*>(g_swiffHost)->addRank(id, a, b, c, name);
    }
    void setArgFromString(int index, const std::string& value) override
    {
        BF2_CC_CONVERT(int, 1)
        BF2_CC_CONVERT(int, 2)
        BF2_CC_CONVERT(int, 3)
        BF2_CC_CONVERT(int, 4)
        BF2_CC_CONVERT(std::string, 5)
    }
};

// awards.con: `swiffHost.addAward 0 <id> <level> <priority> "bf2"`. The same reads as addRank, then
// +0x2A0 takes the string by value - the executor copies its local copy a second time into the
// argument area (4115A4).
class AddAwardBinding : public SwiffHostConsoleBinding {
public:
    AddAwardBinding() : SwiffHostConsoleBinding("addAward", 5)
    {
        argument(0, "int"); argument(1, "int"); argument(2, "int"); argument(3, "int");
        argument(4, "std::string");
        conversionFlags(5);
    }
    void executeObjectMethod() override
    {
        if (m_argCount != 5) return;
        const int first = BF2_CC_ARG(int, 0);
        const int id = BF2_CC_ARG(int, 1);
        const int level = BF2_CC_ARG(int, 2);
        const int priority = BF2_CC_ARG(int, 3);
        const std::string mod(*m_args[4]);
        m_hasReturnValue = false;
        static_cast<ui::ISwiffHost*>(g_swiffHost)->slot2A0(first, id, level, priority, mod);
    }
    void setArgFromString(int index, const std::string& value) override
    {
        BF2_CC_CONVERT(int, 1)
        BF2_CC_CONVERT(int, 2)
        BF2_CC_CONVERT(int, 3)
        BF2_CC_CONVERT(int, 4)
        BF2_CC_CONVERT(std::string, 5)
    }
};

class AddGameModeBinding : public SwiffHostConsoleBinding {
public:
    AddGameModeBinding() : SwiffHostConsoleBinding("addGameMode", 2)
    {
        argument(0, "std::string"); argument(1, "std::string");
        conversionFlags(2);
    }
    void executeObjectMethod() override
    {
        if (m_argCount != 2) return;
        const std::string mode(*m_args[0]);
        const std::string name(*m_args[1]);
        m_hasReturnValue = false;
        static_cast<ui::ISwiffHost*>(g_swiffHost)->addGameMode(mode, name);
    }
    void setArgFromString(int index, const std::string& value) override
    {
        BF2_CC_CONVERT(std::string, 1)
        BF2_CC_CONVERT(std::string, 2)
    }
};

// Binds addCredit(string, int), appending a copied text line and its category to the host's credits.
class AddCreditBinding : public SwiffHostConsoleBinding {
public:
    AddCreditBinding() : SwiffHostConsoleBinding("addCredit", 2)
    {
        argument(0, "std::string"); argument(1, "int");
        conversionFlags(2);
    }
    void executeObjectMethod() override
    {
        if (m_argCount != 2) return;
        const std::string text(*m_args[0]);
        const int value = BF2_CC_ARG(int, 1);
        m_hasReturnValue = false;
        static_cast<ui::ISwiffHost*>(g_swiffHost)->addEntryEC8(text, value);
    }
    void setArgFromString(int index, const std::string& value) override
    {
        BF2_CC_CONVERT(std::string, 1)
        BF2_CC_CONVERT(int, 2)
    }
};

// credits.con's scroller setup: `setScrollFadeSpeed 200` -> +0x318 (one store, 0x488DF0).
class SetScrollFadeSpeedBinding : public SwiffHostConsoleBinding {
public:
    SetScrollFadeSpeedBinding() : SwiffHostConsoleBinding("setScrollFadeSpeed", 1)
    {
        argument(0, "int");
        conversionFlags(1);
    }
    void executeObjectMethod() override
    {
        if (m_argCount != 1) return;
        const int speed = BF2_CC_ARG(int, 0);
        m_hasReturnValue = false;
        static_cast<ui::ISwiffHost*>(g_swiffHost)->setIntF08(speed);
    }
    void setArgFromString(int index, const std::string& value) override
    { BF2_CC_CONVERT(int, 1) }
};

// `setScrollSpeed 1200` -> +0x32C (clamped to 500..4000 by the host, 0x488F20).
class SetScrollSpeedBinding : public SwiffHostConsoleBinding {
public:
    SetScrollSpeedBinding() : SwiffHostConsoleBinding("setScrollSpeed", 1)
    {
        argument(0, "float");
        conversionFlags(1);
    }
    void executeObjectMethod() override
    {
        if (m_argCount != 1) return;
        const float speed = BF2_CC_ARG(float, 0);
        m_hasReturnValue = false;
        static_cast<ui::ISwiffHost*>(g_swiffHost)->setFloatF0C(speed);
    }
    void setArgFromString(int index, const std::string& value) override
    { BF2_CC_CONVERT(float, 1) }
};

// `setScrollerRect 0 118 1024 668` -> +0x34C (four stores, 0x489020).
class SetScrollerRectBinding : public SwiffHostConsoleBinding {
public:
    SetScrollerRectBinding() : SwiffHostConsoleBinding("setScrollerRect", 4)
    {
        argument(0, "int"); argument(1, "int"); argument(2, "int"); argument(3, "int");
        conversionFlags(4);
    }
    void executeObjectMethod() override
    {
        if (m_argCount != 4) return;
        const int x = BF2_CC_ARG(int, 0);
        const int y = BF2_CC_ARG(int, 1);
        const int width = BF2_CC_ARG(int, 2);
        const int height = BF2_CC_ARG(int, 3);
        m_hasReturnValue = false;
        static_cast<ui::ISwiffHost*>(g_swiffHost)->setRect(x, y, width, height);
    }
    void setArgFromString(int index, const std::string& value) override
    {
        BF2_CC_CONVERT(int, 1)
        BF2_CC_CONVERT(int, 2)
        BF2_CC_CONVERT(int, 3)
        BF2_CC_CONVERT(int, 4)
    }
};

void loadImage(const std::string& name)
{ static_cast<ui::ISwiffHost*>(g_swiffHost)->preloadTexture(name); }

// BF2.exe constructor 0x4110C1, executor 0x41117F, gate 0x411970; initializer 0x841837.
// Dynamic integer property, host slots +0x290/+0x294, without clamping.
// BF2.exe 0x004110C1, 0x00411132, 0x0041117F, 0x00411970.

// Static initialization order follows BF2.exe 0x84184D..0x8418FD.

// BF2.exe constructor 0x411A71, executor 0x411AE2, initializer 0x8418A5: discard preloadTexture's bool.
// BF2.exe 0x00411A71, 0x00411AE2, 0x00411B24.

// BF2.exe constructor 0x411D60, executor 0x411E1E, initializer 0x8418E7: required Boolean, void result.
// BF2.exe 0x00411D60, 0x00411DD1, 0x00411E1E.

} } // namespace

ConsoleObjects::ConsoleObjectList& swiffHostConsoleObjects() { return swiff_host_console::bindingStorage(); }
void registerSwiffHostConsoleObjects()
{ mainConsoleObjects->registerConsoleObjects(swiffHostConsoleObjects()); }
void unregisterSwiffHostConsoleObjects()
{ mainConsoleObjects->unregisterConsoleObjects(swiffHostConsoleObjects()); }

} }
#endif // !dedicated

// [INFERRED] Console bindings for LocalProfile and GlobalSettings script properties.
// The method set follows profile scripts and the profile writer; generated binding
// names and active-singleton checks are inferred. Both objects use end-user access.
#include "../Core/BuildConfig.h"

#if !DEDICATED

#include "LocalProfileManager.h"
#include "GlobalSettings.h"
#include "../Core/ConsoleObjectMacro.h"
#include "Main/BF2ClientSeams.h"        // g_localProfileManager, ds:0x987364

#include <string>

namespace dice {
namespace hfe {
namespace {

const char* const kLocalProfileConsoleTag = "menu.swiffHost";

ILocalProfileManager* localProfiles()
{
    return static_cast<ILocalProfileManager*>(g_localProfileManager);
}

// Each forwarder is the executor body the generator would have emitted: the singleton, then the
// interface call. No guard here - the row's active check is what keeps the executor away from a
// missing singleton.
void consoleProfileSetName(const std::string& value)        { localProfiles()->setName(value); }
void consoleProfileSetNick(const std::string& value)        { localProfiles()->setNick(value); }
void consoleProfileSetGamespyNick(const std::string& value) { localProfiles()->setGamespyNick(value); }
void consoleProfileSetEmail(const std::string& value)       { localProfiles()->setEmail(value); }

// saveCurrentProfile writes the password through PasswordCodec::encode, so the script's single
// argument is always the encoded form and the manager's second parameter is the "this text is
// encoded" flag it decodes on.
void consoleProfileSetPassword(const std::string& value)    { localProfiles()->setPassword(value, true); }

void consoleProfileSetTotalPlayedTime(float value)          { localProfiles()->setTotalPlayedTime(value); }
void consoleProfileSetNumTimesLoggedIn(int value)           { localProfiles()->setNumTimesLoggedIn(value); }

void consoleProfileAddDemoBookmark(const std::string& field00, const std::string& field1c,
                                   const std::string& field38, const std::string& field54)
{
    localProfiles()->addDemoBookmark(field00, field1c, field38, field54);
}

// Global.con holds the default profile selection and name prefix at the profiles root.
IGlobalSettings* globalSettings()
{
    return static_cast<IGlobalSettings*>(g_globalSettings);
}

// The interface takes these by value, as the retail setters do (retn 1Ch).
void consoleGlobalSetDefaultUser(const std::string& value) { globalSettings()->setDefaultUser(value); }
void consoleGlobalSetNamePrefix(const std::string& value)  { globalSettings()->setNamePrefix(value); }

} // namespace

// : SetConsoleClassDefaults("LocalProfile", access 1, category 0). Console dispatch is
// case-insensitive, so the scripts' exact spelling does not matter.

// BF2.exe 0x00412043, 0x004120C0, 0x00412137.

// BF2.exe 0x004121AC, 0x00412229, 0x004122A3.

// BF2.exe 0x00412318, 0x00412395, 0x0041240F.

// BF2.exe 0x00412484, 0x00412501, 0x0041250D, 0x00412587.

// BF2.exe 0x004125FC, 0x0041267C, 0x004126BD.

// BF2.exe 0x00412732, 0x004127A3, 0x004127F0.

// BF2.exe constructor 0x412839, executor 0x41288C, gate 0x412501: the manager's +0x40 Boolean result.
// BF2.exe 0x00412839, 0x0041288C.

// : SetConsoleClassDefaults("GlobalSettings", access 1, category 0). Both objects share
// one binding list, as HeightmapConsole.cpp's pair does, so one registration covers them.

// Compatibility alias of moduleGameConsoleObjects; do not register separately.
ConsoleObjectList& localProfileConsoleObjects()
{
    return consoleBindingList(kLocalProfileConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !dedicated

// Client console bindings used to read and write profile settings.
// [CHOSEN] Translation-unit placement; no retail __FILE__ attests this filename.
// Bindings retain their receiver signatures and client-only compilation boundary.

#include <string>

#include "../Core/BuildConfig.h"

#if !DEDICATED

#include "../Core/ConsoleObjectMacro.h"
#include "AudioSettings.h"
#include "GameServerSettings.h"
#include "GeneralSettings.h"
#include "HapticSettings.h"
#include "VideoSettings.h"
#include "Main/BF2ClientSeams.h"        // g_audioSettings ... g_gameServerSettings (ds:0x987354..0x987394)

namespace dice {
namespace hfe {

namespace {

// Registration tag for settings console methods; ModuleGame must register this list.
const char* const kSettingsConsoleTag = "menu.swiffHost";

// The five receivers, re-read on every use as each executor re-reads its global. The singleton
// slots hold the object's IBase*. Keep the interface receiver used by the original virtual calls;
// a null slot casts to null (the active tests below rely on it).
IAudioSettings* audioSettings()                                         // ds:0x987384
{
    return static_cast<IAudioSettings*>(g_audioSettings);
}
IVideoSettings* videoSettings()                                         // ds:0x987388
{
    return static_cast<IVideoSettings*>(g_videoSettings);
}
IGeneralSettings* generalSettings()                                     // ds:0x987390
{
    return static_cast<IGeneralSettings*>(g_generalSettings);
}
IHapticSettings* hapticSettings()                                       // ds:0x987394
{
    return static_cast<IHapticSettings*>(g_hapticSettings);
}
IGameServerSettings* gameServerSettings()                               // ds:0x987354
{
    return static_cast<IGameServerSettings*>(g_gameServerSettings);
}

// Converts the console float to bool; zero is false and NaN is true.
void gameServerSetNoVehicles(float value)
{
    gameServerSettings()->setNoVehicles(value != 0.0f);                 // +0x1B4
}

} // namespace

// Audio properties edit the pending settings record when its singleton is available.

// voipEnabled: ctor 412C7F, exec 412D3D (+0x38 / +0x3C), conv 412CF0 (>> bool), ret 7611C7

// voipPlaybackVolume: ctor 412D8E, exec 412E4C (+0x40 / +0x44), conv 412DFF (>> float), ret 51343E

// voipCaptureVolume: ctor 412E95, exec 412F53 (+0x48 / +0x4C), conv 412F06, ret 51343E

// voipCaptureThreshold: ctor 412F9C, exec 413066 (+0x50 / +0x54), conv 413019, ret 51343E

// voipBoostEnabled: ctor 4130AF, exec 41316D (+0x58 / +0x5C), conv 413120, ret 7611C7

// voipUsePushToTalk: ctor 4131BE, exec 41327C (+0x60 / +0x64), conv 41322F, ret 7611C7

// provider: ctor 4132CD (constructs the +0xA4 string first), exec 41334A (+0x68 sret copy into +0xA4 /
// +0x6C by value), conv 4133D1 (dead string branch), ret 7709E2

// soundQuality: ctor 413446, exec 4134C3 (+0x70 / +0x74), conv 41354A, ret 7709E2

// effectsVolume: ctor 4135BF, exec 41367D (+0x78 / +0x7C), conv 413630, ret 51343E

// musicVolume: ctor 4136C6, exec 413784 (+0x80 / +0x84), conv 413737, ret 51343E

// helpVoiceVolume: ctor 4137D3, exec 413891 (+0x88 / +0x8C), conv 413844, ret 51343E

// englishOnlyVoices: ctor 4138E0, exec 41399E (+0x90 / +0x94), conv 413951, ret 7611C7

// enableEAX: ctor 4139F5, exec 413AB3 (+0x98 / +0x9C), conv 413A66, ret 7611C7

// alwaysAllowSystemOpenAL: ctor 413B0A, exec 413BC8 (+0xA8 / +0xAC), conv 413B7B, ret 7611C7

// forceNumberOfVoices: ctor 413C1F, exec 413CDD (+0xB0 / +0xB4), conv 413C90 (>> int), ret 439A64

// Video setters edit the pending record; string arguments are passed by value.

// setTerrainQuality: ctor 413D29, exec 413DE7 -> +0x44, conv 413D9A (>> int)

// setGeometryQuality: ctor 413E08, exec 413EC6 -> +0x4C, conv 413E79

// setLightingQuality: ctor 413EE7, exec 413FA5 -> +0x54, conv 413F58

// setDynamicLightingQuality: ctor 413FC6, exec 414084 -> +0x5C, conv 414037

// setDynamicShadowsQuality: ctor 4140A5, exec 414163 -> +0x64, conv 414116

// setEffectsQuality: ctor 414184, exec 414242 -> +0x6C, conv 4141F5

// setTextureQuality: ctor 414263, exec 414321 -> +0x74, conv 4142D4

// setTextureFilteringQuality: ctor 414342, exec 414400 -> +0x7C, conv 4143B3

// setResolution: ctor 414421, exec 41449E -> +0x84 (by value), conv 4144F0 (dead string branch)

// setAntialiasing: ctor 414565, exec 4145D6 -> +0x8C (by value), conv 414628

// setViewDistanceScale: ctor 41469D, exec 41475B -> +0x94, conv 41470E (>> float)

// setVideoOptionScheme: ctor 414782, exec 414840 -> +0xDC, conv 4147F3

// General settings console methods, registered in constructor order.

// Adds a new favourite, optionally queries it through the movie host, and removes it from history.
// Existing favourites are ignored.

// Restores a saved history row using its persisted play count, then queries the browser history list.

// setPlayedVOHelp "<name>" - ctor 414CFC, exec 414D6D -> +0x114(const std::string&) (the ONE string row
// here passing a reference to its temporary, not a by-value copy), conv 414DAF.

// setSortKey: ctor 414E24, exec 414E95 -> +0x2C (by value), conv 414EE4

// setSortOrder: ctor 414F59, exec 415017 -> +0x34, conv 414FCA (>> int)

// setNumRoundsPlayed: ctor 415038, exec 4150F6 -> +0x3C, conv 4150A9

// setServerFilter: ctor 415117, exec 415188 -> +0x44 (by value), conv 4151D7

// setHUDTransparency: ctor 41524C, exec 41530A -> +0x4C, conv 4152BD (>> float)

// setCrosshairColor r g b a - ctor 41532E (min 4 / max 4, four ints), exec 4154E9 -> +0x54(r, g, b, a),
// conv 4153F2

// setBuddytagColor r g b - ctor 415522 (min 3 / max 3), exec 415689 -> +0x5C(r, g, b), conv 4155CA

// setSquadtagColor r g b - ctor 4156BA, exec 415821 -> +0x64(r, g, b), conv 415762

// setMinimapRotate: ctor 415852, exec 415910 -> +0x6C, conv 4158C3 (>> bool)

// setMinimapTransparency: ctor 41593B, exec 415A05 -> +0x74, conv 4159B8

// setViewIntroMovie: ctor 415A29, exec 415AE7 -> +0x7C, conv 415A9A

// setOutOfVoting: ctor 415B12, exec 415BD0 -> +0x84, conv 415B83

// setBFTVSaveDirectory: ctor 415BFE, exec 415C6F -> +0x8C (by value), conv 415CC1

// setConfirmQuit: ctor 415D36, exec 415DF4 -> +0x94, conv 415DA7

// setMapIconAlphaTransparency: ctor 415E22, exec 415EE0 -> +0x9C, conv 415E93

// setUseAdvancedServerBrowser: ctor 415F07, exec 415FC5 -> +0xA4, conv 415F78

// setUseBots: ctor 415FF3, exec 4160B1 -> +0xAC, conv 416064

// setMaxBots: ctor 4160DF, exec 41619D -> +0xB4, conv 416150

// setMaxBotsIncludeHumans: ctor 4161C1, exec 41627F -> +0xBC, conv 416232

// setBotSkill: ctor 4162AD, exec 41636B -> +0xC4, conv 41631E

// setAllowPunkBuster: ctor 416392, exec 416450 -> +0xD4, conv 416403

// setItemSelectionReverseItems: ctor 41647E, exec 41653C -> +0xDC, conv 4164EF

// setToggleFilters: ctor 41656A, exec 416628 -> +0x108 (the whole mask), conv 4165DB

// setAutoReload: ctor 41664C, exec 41670A -> +0xE4, conv 4166BD

// setAutoReady: ctor 416738, exec 4167F6 -> +0xFC, conv 4167A9

// setConnectionType: ctor 416824, exec 4168E2 -> +0x104, conv 416895

// setLCDDisplayModes: ctor 416906 (name 0x883E84 stored at 0x416913, return type "void" 0x881214 at
// +0x4C by 0x416943), exec 4169C4 -> +0x160, conv 416977

// [CHOSEN, not recovered] Owner's tutorial option, saved with the general settings.
// Only these new commands are available at end-user access; retail bindings keep access 2.

// Haptic settings use console access level 1. The load binding reloads the current
// profile file and returns its Boolean result.

// load: ctor 4169F2, exec 416A45 -> +0x28, conv 57DD1F; tree method reloadCurrentProfileFile

// setForceCapX: ctor 416A6D, exec 416B2B -> +0x30, conv 416ADE

// setForceCapY: ctor 416B4F, exec 416C0D -> +0x38, conv 416BC0

// setForceCapZ: ctor 416C31, exec 416CEF -> +0x40, conv 416CA2

// setControlBoxLength: ctor 416D13, exec 416E7A -> +0x48, conv 416DBB

// setControlBoxStiffness: ctor 416EB2, exec 417019 -> +0x50, conv 416F5A

// setControlBoxLengthSOLDIER: ctor 417051, exec 4171B8 -> +0x58, conv 4170F9

// setControlBoxStiffnessSOLDIER: ctor 4171F0, exec 417357 -> +0x60, conv 417298

// setControlBoxLengthLAND: ctor 41738F, exec 4174F6 -> +0x88, conv 417437

// setControlBoxStiffnessLAND: ctor 417531, exec 417698 -> +0x90, conv 4175D9

// setControlBoxLengthAIR: ctor 4176D3, exec 41783A -> +0x68, conv 41777B

// setControlBoxStiffnessAIR: ctor 417872, exec 4179D9 -> +0x70, conv 41791A

// setControlBoxLengthHELI: ctor 417A11, exec 417B78 -> +0x78, conv 417AB9

// setControlBoxStiffnessHELI: ctor 417BB0, exec 417D17 -> +0x80, conv 417C58

// setControlBoxLengthSEA: ctor 417D52, exec 417EB9 -> +0x98, conv 417DFA

// setControlBoxStiffnessSEA: ctor 417EF4, exec 41805B -> +0xA0, conv 417F9C

// setAimSensitivity: ctor 418096, exec 4181FD -> +0xA8, conv 41813E

// setAimSensitivityLength: ctor 418238, exec 41839F -> +0xB0, conv 4182E0

// setTurnSensitivity: ctor 4183DA, exec 41854D -> +0xB8, conv 41848E

// setAimSensitivitySOLDIER: ctor 418588, exec 4186EF -> +0xC0, conv 418630

// setAimSensitivityLengthSOLDIER: ctor 41872A, exec 418891 -> +0xC8, conv 4187D2

// setTurnSensitivitySOLDIER: ctor 4188CC, exec 418A33 -> +0xD0, conv 418974

// setAimSensitivityLAND: ctor 418A6E, exec 418BD5 -> +0x108, conv 418B16

// setAimSensitivityLengthLAND: ctor 418C10, exec 418D77 -> +0x110, conv 418CB8

// setTurnSensitivityLAND: ctor 418DB2, exec 418F19 -> +0x118, conv 418E5A

// setAimSensitivityAIR: ctor 418F54, exec 4190BB -> +0xD8, conv 418FFC

// setAimSensitivityLengthAIR: ctor 4190F6, exec 41925D -> +0xE0, conv 41919E

// setTurnSensitivityAIR: ctor 419298, exec 4193FF -> +0xE8, conv 419340

// setAimSensitivityHELI: ctor 41943A, exec 4195A1 -> +0xF0, conv 4194E2

// setAimSensitivityLengthHELI: ctor 4195DC, exec 419743 -> +0xF8, conv 419684

// setTurnSensitivityHELI: ctor 41977E, exec 4198E5 -> +0x100, conv 419826

// setAimSensitivitySEA: ctor 419920, exec 419A87 -> +0x120, conv 4199C8

// setAimSensitivityLengthSEA: ctor 419AC2, exec 419C29 -> +0x128, conv 419B6A

// setTurnSensitivitySEA: ctor 419C64, exec 419DCB -> +0x130, conv 419D0C

// setPhysicsSOLDIERScale: ctor 419E06, exec 419F6D -> +0x138, conv 419EAE

// setPhysicsSOLDIERScaleXLow: ctor 419FA8, exec 41A066 -> +0x140, conv 41A019

// setPhysicsSOLDIERScaleYLow: ctor 41A08D, exec 41A14B -> +0x148, conv 41A0FE

// setPhysicsSOLDIERScaleZLow: ctor 41A172, exec 41A230 -> +0x150, conv 41A1E3

// setPhysicsSOLDIERTransitionValueMed: ctor 41A257, exec 41A315 -> +0x190, conv 41A2C8

// setPhysicsSOLDIERScaleXMed: ctor 41A33C, exec 41A3FA -> +0x158, conv 41A3AD

// setPhysicsSOLDIERScaleYMed: ctor 41A421, exec 41A4DF -> +0x160, conv 41A492

// setPhysicsSOLDIERScaleZMed: ctor 41A506, exec 41A5C4 -> +0x168, conv 41A577

// setPhysicsSOLDIERTransitionValueHigh: ctor 41A5EB, exec 41A6A9 -> +0x198, conv 41A65C

// setPhysicsSOLDIERScaleXHigh: ctor 41A6D0, exec 41A78E -> +0x170, conv 41A741

// setPhysicsSOLDIERScaleYHigh: ctor 41A7B5, exec 41A873 -> +0x178, conv 41A826

// setPhysicsSOLDIERScaleZHigh: ctor 41A89A, exec 41A958 -> +0x180, conv 41A90B

// setPhysicsSOLDIERSmoothTimeXLow: ctor 41A97F, exec 41AA3D -> +0x1B8, conv 41A9F0

// setPhysicsSOLDIERSmoothTimeYLow: ctor 41AA61, exec 41AB1F -> +0x1C0, conv 41AAD2

// setPhysicsSOLDIERSmoothTimeZLow: ctor 41AB43, exec 41AC01 -> +0x1C8, conv 41ABB4

// setPhysicsSOLDIERSmoothTimeXMed: ctor 41AC25, exec 41ACE3 -> +0x1D0, conv 41AC96

// setPhysicsSOLDIERSmoothTimeYMed: ctor 41AD07, exec 41ADC5 -> +0x1D8, conv 41AD78

// setPhysicsSOLDIERSmoothTimeZMed: ctor 41ADE9, exec 41AEA7 -> +0x1E0, conv 41AE5A

// setPhysicsSOLDIERSmoothTimeXHigh: ctor 41AECB, exec 41AF89 -> +0x1E8, conv 41AF3C

// setPhysicsSOLDIERSmoothTimeYHigh: ctor 41AFAD, exec 41B06B -> +0x1F0, conv 41B01E

// setPhysicsSOLDIERSmoothTimeZHigh: ctor 41B08F, exec 41B14D -> +0x1F8, conv 41B100

// setPhysicsLANDScale: ctor 41B171, exec 41B2D8 -> +0x200, conv 41B219

// setPhysicsLANDScaleXLow: ctor 41B313, exec 41B3D1 -> +0x208, conv 41B384

// setPhysicsLANDScaleYLow: ctor 41B3F8, exec 41B4B6 -> +0x210, conv 41B469

// setPhysicsLANDScaleZLow: ctor 41B4DD, exec 41B59B -> +0x218, conv 41B54E

// setPhysicsLANDTransitionValueMed: ctor 41B5C2, exec 41B680 -> +0x258, conv 41B633

// setPhysicsLANDScaleXMed: ctor 41B6A7, exec 41B765 -> +0x220, conv 41B718

// setPhysicsLANDScaleYMed: ctor 41B78C, exec 41B84A -> +0x228, conv 41B7FD

// setPhysicsLANDScaleZMed: ctor 41B871, exec 41B92F -> +0x230, conv 41B8E2

// setPhysicsLANDTransitionValueHigh: ctor 41B956, exec 41BA14 -> +0x260, conv 41B9C7

// setPhysicsLANDScaleXHigh: ctor 41BA3B, exec 41BAF9 -> +0x238, conv 41BAAC

// setPhysicsLANDScaleYHigh: ctor 41BB20, exec 41BBDE -> +0x240, conv 41BB91

// setPhysicsLANDScaleZHigh: ctor 41BC05, exec 41BCD6 -> +0x248, conv 41BC89

// setPhysicsLANDSmoothTimeXLow: ctor 41BCFD, exec 41BDBB -> +0x280, conv 41BD6E

// setPhysicsLANDSmoothTimeYLow: ctor 41BDDF, exec 41BE9D -> +0x288, conv 41BE50

// setPhysicsLANDSmoothTimeZLow: ctor 41BEC1, exec 41BF7F -> +0x290, conv 41BF32

// setPhysicsLANDSmoothTimeXMed: ctor 41BFA3, exec 41C061 -> +0x298, conv 41C014

// setPhysicsLANDSmoothTimeYMed: ctor 41C085, exec 41C143 -> +0x2A0, conv 41C0F6

// setPhysicsLANDSmoothTimeZMed: ctor 41C167, exec 41C225 -> +0x2A8, conv 41C1D8

// setPhysicsLANDSmoothTimeXHigh: ctor 41C249, exec 41C307 -> +0x2B0, conv 41C2BA

// setPhysicsLANDSmoothTimeYHigh: ctor 41C32B, exec 41C3E9 -> +0x2B8, conv 41C39C

// setPhysicsLANDSmoothTimeZHigh: ctor 41C40D, exec 41C4CB -> +0x2C0, conv 41C47E

// setPhysicsAIRScale: ctor 41C4EF, exec 41C656 -> +0x2C8, conv 41C597

// setPhysicsAIRScaleXLow: ctor 41C691, exec 41C74F -> +0x2D0, conv 41C702

// setPhysicsAIRScaleYLow: ctor 41C776, exec 41C834 -> +0x2D8, conv 41C7E7

// setPhysicsAIRScaleZLow: ctor 41C85B, exec 41C919 -> +0x2E0, conv 41C8CC

// setPhysicsAIRTransitionValueMed: ctor 41C940, exec 41C9FE -> +0x320, conv 41C9B1

// setPhysicsAIRScaleXMed: ctor 41CA25, exec 41CAE3 -> +0x2E8, conv 41CA96

// setPhysicsAIRScaleYMed: ctor 41CB0A, exec 41CBC8 -> +0x2F0, conv 41CB7B

// setPhysicsAIRScaleZMed: ctor 41CBEF, exec 41CCAD -> +0x2F8, conv 41CC60

// setPhysicsAIRTransitionValueHigh: ctor 41CCD4, exec 41CD92 -> +0x328, conv 41CD45

// setPhysicsAIRScaleXHigh: ctor 41CDB9, exec 41CE77 -> +0x300, conv 41CE2A

// setPhysicsAIRScaleYHigh: ctor 41CE9E, exec 41CF5C -> +0x308, conv 41CF0F

// setPhysicsAIRScaleZHigh: ctor 41CF83, exec 41D041 -> +0x310, conv 41CFF4

// setPhysicsAIRSmoothTimeXLow: ctor 41D068, exec 41D126 -> +0x348, conv 41D0D9

// setPhysicsAIRSmoothTimeYLow: ctor 41D14A, exec 41D208 -> +0x350, conv 41D1BB

// setPhysicsAIRSmoothTimeZLow: ctor 41D22C, exec 41D2EA -> +0x358, conv 41D29D

// setPhysicsAIRSmoothTimeXMed: ctor 41D30E, exec 41D3CC -> +0x360, conv 41D37F

// setPhysicsAIRSmoothTimeYMed: ctor 41D3F0, exec 41D4AE -> +0x368, conv 41D461

// setPhysicsAIRSmoothTimeZMed: ctor 41D4D2, exec 41D590 -> +0x370, conv 41D543

// setPhysicsAIRSmoothTimeXHigh: ctor 41D5B4, exec 41D672 -> +0x378, conv 41D625

// setPhysicsAIRSmoothTimeYHigh: ctor 41D696, exec 41D754 -> +0x380, conv 41D707

// setPhysicsAIRSmoothTimeZHigh: ctor 41D778, exec 41D836 -> +0x388, conv 41D7E9

// setPhysicsHELIScale: ctor 41D85A, exec 41D9C1 -> +0x390, conv 41D902

// setPhysicsHELIScaleXLow: ctor 41D9FC, exec 41DABA -> +0x398, conv 41DA6D

// setPhysicsHELIScaleYLow: ctor 41DAE1, exec 41DB9F -> +0x3A0, conv 41DB52

// setPhysicsHELIScaleZLow: ctor 41DBC6, exec 41DC84 -> +0x3A8, conv 41DC37

// setPhysicsHELITransitionValueMed: ctor 41DCAB, exec 41DD69 -> +0x3E8, conv 41DD1C

// setPhysicsHELIScaleXMed: ctor 41DD90, exec 41DE4E -> +0x3B0, conv 41DE01

// setPhysicsHELIScaleYMed: ctor 41DE75, exec 41DF33 -> +0x3B8, conv 41DEE6

// setPhysicsHELIScaleZMed: ctor 41DF5A, exec 41E018 -> +0x3C0, conv 41DFCB

// setPhysicsHELITransitionValueHigh: ctor 41E03F, exec 41E0FD -> +0x3F0, conv 41E0B0

// setPhysicsHELIScaleXHigh: ctor 41E124, exec 41E1E2 -> +0x3C8, conv 41E195

// setPhysicsHELIScaleYHigh: ctor 41E209, exec 41E2C7 -> +0x3D0, conv 41E27A

// setPhysicsHELIScaleZHigh: ctor 41E2EE, exec 41E3AC -> +0x3D8, conv 41E35F

// setPhysicsHELISmoothTimeXLow: ctor 41E3D3, exec 41E491 -> +0x410, conv 41E444

// setPhysicsHELISmoothTimeYLow: ctor 41E4B5, exec 41E573 -> +0x418, conv 41E526

// setPhysicsHELISmoothTimeZLow: ctor 41E597, exec 41E655 -> +0x420, conv 41E608

// setPhysicsHELISmoothTimeXMed: ctor 41E679, exec 41E737 -> +0x428, conv 41E6EA

// setPhysicsHELISmoothTimeYMed: ctor 41E75B, exec 41E819 -> +0x430, conv 41E7CC

// setPhysicsHELISmoothTimeZMed: ctor 41E83D, exec 41E8FB -> +0x438, conv 41E8AE

// setPhysicsHELISmoothTimeXHigh: ctor 41E91F, exec 41E9DD -> +0x440, conv 41E990

// setPhysicsHELISmoothTimeYHigh: ctor 41EA01, exec 41EABF -> +0x448, conv 41EA72

// setPhysicsHELISmoothTimeZHigh: ctor 41EAE3, exec 41EBA1 -> +0x450, conv 41EB54

// setPhysicsSEAScale: ctor 41EBC5, exec 41ED2C -> +0x458, conv 41EC6D

// setPhysicsSEAScaleXLow: ctor 41ED67, exec 41EE25 -> +0x460, conv 41EDD8

// setPhysicsSEAScaleYLow: ctor 41EE4C, exec 41EF0A -> +0x468, conv 41EEBD

// setPhysicsSEAScaleZLow: ctor 41EF31, exec 41EFEF -> +0x470, conv 41EFA2

// setPhysicsSEATransitionValueMed: ctor 41F016, exec 41F0D4 -> +0x4B0, conv 41F087

// setPhysicsSEAScaleXMed: ctor 41F0FB, exec 41F1B9 -> +0x478, conv 41F16C

// setPhysicsSEAScaleYMed: ctor 41F1E0, exec 41F29E -> +0x480, conv 41F251

// setPhysicsSEAScaleZMed: ctor 41F2C5, exec 41F383 -> +0x488, conv 41F336

// setPhysicsSEATransitionValueHigh: ctor 41F3AA, exec 41F468 -> +0x4B8, conv 41F41B

// setPhysicsSEAScaleXHigh: ctor 41F48F, exec 41F54D -> +0x490, conv 41F500

// setPhysicsSEAScaleYHigh: ctor 41F574, exec 41F632 -> +0x498, conv 41F5E5

// setPhysicsSEAScaleZHigh: ctor 41F659, exec 41F717 -> +0x4A0, conv 41F6CA

// setPhysicsSEASmoothTimeXLow: ctor 41F73E, exec 41F7FC -> +0x4D8, conv 41F7AF

// setPhysicsSEASmoothTimeYLow: ctor 41F820, exec 41F8DE -> +0x4E0, conv 41F891

// setPhysicsSEASmoothTimeZLow: ctor 41F902, exec 41F9C0 -> +0x4E8, conv 41F973

// setPhysicsSEASmoothTimeXMed: ctor 41F9E4, exec 41FAA2 -> +0x4F0, conv 41FA55

// setPhysicsSEASmoothTimeYMed: ctor 41FAC6, exec 41FB84 -> +0x4F8, conv 41FB37

// setPhysicsSEASmoothTimeZMed: ctor 41FBA8, exec 41FC66 -> +0x500, conv 41FC19

// setPhysicsSEASmoothTimeXHigh: ctor 41FC8A, exec 41FD48 -> +0x508, conv 41FCFB

// setPhysicsSEASmoothTimeYHigh: ctor 41FD6C, exec 41FE2A -> +0x510, conv 41FDDD

// setPhysicsSEASmoothTimeZHigh: ctor 41FE4E, exec 41FF0C -> +0x518, conv 41FEBF

// setDamageScale: ctor 41FF30, exec 41FFEE -> +0x520, conv 41FFA1

// setRecoilPunchScalePISTOL: ctor 420015, exec 4200D3 -> +0x5E8, conv 420086

// setRecoilPunchTimePISTOL: ctor 4200FA, exec 4201B8 -> +0x5F0, conv 42016B

// setRecoilYawScalePISTOL: ctor 4201DF, exec 42029D -> +0x5F8, conv 420250

// setRecoilPitchScalePISTOL: ctor 4202C4, exec 420382 -> +0x600, conv 420335

// setRecoilPunchScaleRIFLE: ctor 4203A9, exec 420467 -> +0x548, conv 42041A

// setRecoilPunchTimeRIFLE: ctor 42048E, exec 42054C -> +0x550, conv 4204FF

// setRecoilYawScaleRIFLE: ctor 420573, exec 420631 -> +0x558, conv 4205E4

// setRecoilPitchScaleRIFLE: ctor 420658, exec 420716 -> +0x560, conv 4206C9

// setRecoilPunchScaleCARBINE: ctor 42073D, exec 4207FB -> +0x588, conv 4207AE

// setRecoilPunchTimeCARBINE: ctor 420822, exec 4208E0 -> +0x590, conv 420893

// setRecoilYawScaleCARBINE: ctor 420907, exec 4209C5 -> +0x598, conv 420978

// setRecoilPitchScaleCARBINE: ctor 4209EC, exec 420AAA -> +0x5A0, conv 420A5D

// setRecoilPunchScaleSHOTGUN: ctor 420AD1, exec 420B8F -> +0x648, conv 420B42

// setRecoilPunchTimeSHOTGUN: ctor 420BB6, exec 420C74 -> +0x650, conv 420C27

// setRecoilYawScaleSHOTGUN: ctor 420C9B, exec 420D59 -> +0x658, conv 420D0C

// setRecoilPitchScaleSHOTGUN: ctor 420D80, exec 420E3E -> +0x660, conv 420DF1

// setRecoilPunchScaleSNIPER: ctor 420E65, exec 420F23 -> +0x5C8, conv 420ED6

// setRecoilPunchTimeSNIPER: ctor 420F4A, exec 421008 -> +0x5D0, conv 420FBB

// setRecoilYawScaleSNIPER: ctor 42102F, exec 4210ED -> +0x5D8, conv 4210A0

// setRecoilPitchScaleSNIPER: ctor 421114, exec 4211D2 -> +0x5E0, conv 421185

// setRecoilPunchScaleRIFLELAUNCHER: ctor 4211F9, exec 4212B7 -> +0x568, conv 42126A

// setRecoilPunchTimeRIFLELAUNCHER: ctor 4212DE, exec 42139C -> +0x570, conv 42134F

// setRecoilYawScaleRIFLELAUNCHER: ctor 4213C3, exec 421481 -> +0x578, conv 421434

// setRecoilPitchScaleRIFLELAUNCHER: ctor 4214A8, exec 421566 -> +0x580, conv 421519

// setRecoilPunchScaleLAUNCHER: ctor 42158D, exec 42164B -> +0x608, conv 4215FE

// setRecoilPunchTimeLAUNCHER: ctor 421672, exec 421730 -> +0x610, conv 4216E3

// setRecoilYawScaleLAUNCHER: ctor 421757, exec 421815 -> +0x618, conv 4217C8

// setRecoilPitchScaleLAUNCHER: ctor 42183C, exec 4218FA -> +0x620, conv 4218AD

// setRecoilPunchScaleLMG: ctor 421921, exec 4219DF -> +0x5A8, conv 421992

// setRecoilPunchTimeLMG: ctor 421A06, exec 421AC4 -> +0x5B0, conv 421A77

// setRecoilYawScaleLMG: ctor 421AEB, exec 421BA9 -> +0x5B8, conv 421B5C

// setRecoilPitchScaleLMG: ctor 421BD0, exec 421C8E -> +0x5C0, conv 421C41

// setRecoilPunchScaleSMG: ctor 421CB5, exec 421D73 -> +0x628, conv 421D26

// setRecoilPunchTimeSMG: ctor 421D9A, exec 421E58 -> +0x630, conv 421E0B

// setRecoilYawScaleSMG: ctor 421E7F, exec 421F3D -> +0x638, conv 421EF0

// setRecoilPitchScaleSMG: ctor 421F64, exec 422022 -> +0x640, conv 421FD5

// setRecoilPunchScaleKNIFE: ctor 422049, exec 422107 -> +0x668, conv 4220BA

// setRecoilPunchTimeKNIFE: ctor 42212E, exec 4221EC -> +0x670, conv 42219F

// setRecoilYawScaleKNIFE: ctor 422213, exec 4222D1 -> +0x678, conv 422284

// setRecoilPitchScaleKNIFE: ctor 4222F8, exec 4223B6 -> +0x680, conv 422369

// setRecoilPunchScaleDEFIB: ctor 4223DD, exec 42249B -> +0x688, conv 42244E

// setRecoilPunchTimeDEFIB: ctor 4224C2, exec 422580 -> +0x690, conv 422533

// setRecoilYawScaleDEFIB: ctor 4225A7, exec 422665 -> +0x698, conv 422618

// setRecoilPitchScaleDEFIB: ctor 42268C, exec 42274A -> +0x6A0, conv 4226FD

// setRecoilPunchScaleDROP: ctor 422771, exec 42282F -> +0x6A8, conv 4227E2

// setRecoilPunchTimeDROP: ctor 422856, exec 422914 -> +0x6B0, conv 4228C7

// setRecoilYawScaleDROP: ctor 42293B, exec 4229F9 -> +0x6B8, conv 4229AC

// setRecoilPitchScaleDROP: ctor 422A20, exec 422ADE -> +0x6C0, conv 422A91

// setRecoilPunchScaleTHROWN: ctor 422B05, exec 422BC3 -> +0x6C8, conv 422B76

// setRecoilPunchTimeTHROWN: ctor 422BEA, exec 422CA8 -> +0x6D0, conv 422C5B

// setRecoilYawScaleTHROWN: ctor 422CCF, exec 422D8D -> +0x6D8, conv 422D40

// setRecoilPitchScaleTHROWN: ctor 422DB4, exec 422E72 -> +0x6E0, conv 422E25

// setRecoilPunchScaleV_LMG: ctor 422E99, exec 422F57 -> +0x6E8, conv 422F0A

// setRecoilPunchTimeV_LMG: ctor 422F7E, exec 42303C -> +0x6F0, conv 422FEF

// setRecoilYawScaleV_LMG: ctor 423063, exec 423121 -> +0x6F8, conv 4230D4

// setRecoilPitchScaleV_LMG: ctor 423148, exec 423206 -> +0x700, conv 4231B9

// setRecoilPunchScaleV_HMG: ctor 42322D, exec 4232EB -> +0x708, conv 42329E

// setRecoilPunchTimeV_HMG: ctor 423312, exec 4233D0 -> +0x710, conv 423383

// setRecoilYawScaleV_HMG: ctor 4233F7, exec 4234B5 -> +0x718, conv 423468

// setRecoilPitchScaleV_HMG: ctor 4234DC, exec 42359A -> +0x720, conv 42354D

// setRecoilPunchScaleV_HELIGUN: ctor 4235C1, exec 42367F -> +0x728, conv 423632

// setRecoilPunchTimeV_HELIGUN: ctor 4236A6, exec 423764 -> +0x730, conv 423717

// setRecoilYawScaleV_HELIGUN: ctor 42378B, exec 423849 -> +0x738, conv 4237FC

// setRecoilPitchScaleV_HELIGUN: ctor 423870, exec 42392E -> +0x740, conv 4238E1

// setRecoilPunchScaleV_AIRGUN: ctor 423955, exec 423A13 -> +0x748, conv 4239C6

// setRecoilPunchTimeV_AIRGUN: ctor 423A3A, exec 423AF8 -> +0x750, conv 423AAB

// setRecoilYawScaleV_AIRGUN: ctor 423B1F, exec 423BDD -> +0x758, conv 423B90

// setRecoilPitchScaleV_AIRGUN: ctor 423C04, exec 423CC2 -> +0x760, conv 423C75

// setRecoilPunchScaleV_MISSILE: ctor 423CE9, exec 423DA7 -> +0x768, conv 423D5A

// setRecoilPunchTimeV_MISSILE: ctor 423DCE, exec 423E8C -> +0x770, conv 423E3F

// setRecoilYawScaleV_MISSILE: ctor 423EB3, exec 423F71 -> +0x778, conv 423F24

// setRecoilPitchScaleV_MISSILE: ctor 423F98, exec 424056 -> +0x780, conv 424009

// setRecoilPunchScaleV_ARMORCANNON: ctor 42407D, exec 42413B -> +0x788, conv 4240EE

// setRecoilPunchTimeV_ARMORCANNON: ctor 424162, exec 424220 -> +0x790, conv 4241D3

// setRecoilYawScaleV_ARMORCANNON: ctor 424247, exec 424305 -> +0x798, conv 4242B8

// setRecoilPitchScaleV_ARMORCANNON: ctor 42432C, exec 4243EA -> +0x7A0, conv 42439D

// setRecoilPunchScaleV_COAXIALGUN: ctor 424411, exec 4244CF -> +0x7A8, conv 424482

// setRecoilPunchTimeV_COAXIALGUN: ctor 4244F6, exec 4245B4 -> +0x7B0, conv 424567

// setRecoilYawScaleV_COAXIALGUN: ctor 4245FB, exec 4246B9 -> +0x7B8, conv 42466C

// setRecoilPitchScaleV_COAXIALGUN: ctor 4246E0, exec 42479E -> +0x7C0, conv 424751

// setGeneralShakeScale: ctor 4247C5, exec 424883 -> +0x7D8, conv 424836

// setExplosionShakeScale: ctor 4248AA, exec 424968 -> +0x7E0, conv 42491B

// setSpeedShakeScale: ctor 42498F, exec 424A4D -> +0x7E8, conv 424A00

// addWeaponClassMap: ctor 424A74, exec 424B05 -> +0x7F0, conv 424B4D

// Client mirror of server settings. Preserve the console spelling setAllowNATNegotation;
// setCommunityLogoURL addresses the field currently named setField1D8. setNoVehicles
// advertises a float argument but forwards a bool.

// setServerName: ctor 425472, exec 4254EF -> +0x24, conv 42553E

// setPassword: ctor 4255B3, exec 425624 -> +0x2C, conv 425673

// setInternet: ctor 4256E8, exec 4257A6 -> +0x34, conv 425759

// setMaxPlayers: ctor 4257D1, exec 42588F -> +0x44, conv 425842

// setGameMode: ctor 4258B0, exec 425921 -> +0x4C, conv 425970

// setStartDelay: ctor 4259E5, exec 425AA3 -> +0x54, conv 425A56

// setEndDelay: ctor 425AC4, exec 425B82 -> +0x5C, conv 425B35

// setSpawnTime: ctor 425BA3, exec 425C61 -> +0x64, conv 425C14

// setManDownTime: ctor 425C85, exec 425D43 -> +0x6C, conv 425CF6

// setTicketRatio: ctor 425D67, exec 425E25 -> +0x74, conv 425DD8

// setRoundsPerMap: ctor 425E46, exec 425F04 -> +0x7C, conv 425EB7

// setTimeLimit: ctor 425F25, exec 425FE3 -> +0x84, conv 425F96

// setScoreLimit: ctor 426007, exec 4260C5 -> +0x8C, conv 426078

// setSoldierFF: ctor 4260E9, exec 4261A7 -> +0x94, conv 42615A

// setVehicleFF: ctor 4261CB, exec 426289 -> +0x9C, conv 42623C

// setSoldierSplashFF: ctor 4262AD, exec 42636B -> +0xA4, conv 42631E

// setVehicleSplashFF: ctor 42638F, exec 42644D -> +0xAC, conv 426400

// setPunishTeamKills: ctor 426471, exec 42652F -> +0xB4, conv 4264E2

// setVoteTime: ctor 42655D, exec 42661B -> +0xBC, conv 4265CE

// setMinPlayersForVoting: ctor 42663F, exec 4266FD -> +0xC4, conv 4266B0

// setTeamVoteOnly: ctor 426721, exec 4267DF -> +0xCC, conv 426792

// setVoipEnabled: ctor 42680D, exec 4268CB -> +0xD4, conv 42687E

// setVoipQuality: ctor 4268F9, exec 4269B7 -> +0xDC, conv 42696A

// setVoipServerRemote: ctor 4269DB, exec 426A99 -> +0xE4, conv 426A4C

// setVoipServerRemoteIP: ctor 426AC7, exec 426B38 -> +0xEC, conv 426B8A

// setVoipServerPort: ctor 426BFF, exec 426CBD -> +0xF4, conv 426C70

// setVoipBFClientPort: ctor 426CE1, exec 426D9F -> +0xFC, conv 426D52

// setVoipBFServerPort: ctor 426DC3, exec 426E81 -> +0x104, conv 426E34

// setVoipSharedPassword: ctor 426EA5, exec 426F16 -> +0x10C, conv 426F68

// setGameSpyPort: ctor 426FDD, exec 42709B -> +0x114, conv 42704E

// setAllowNATNegotation: ctor 4270BF, exec 42717D -> +0x11C, conv 427130; tree method setAllowNATNegotiation

// setInterfaceIP: ctor 4271AB, exec 42721C -> +0x124, conv 42726E

// setAutoRecord: ctor 4272E3, exec 4273A1 -> +0x12C, conv 427354

// setTimeBeforeRestartMap: ctor 4273CF, exec 42748D -> +0x154, conv 427440

// setDemoIndexURL: ctor 4274B4, exec 427525 -> +0x134, conv 427577

// setDemoDownloadURL: ctor 4275EC, exec 42765D -> +0x13C, conv 4276AF

// setDemoHook: ctor 427724, exec 427795 -> +0x144, conv 4277E7

// setAdminScript: ctor 42785C, exec 4278CD -> +0x14C, conv 42791F

// setSponsorText: ctor 427994, exec 427A05 -> +0x15C, conv 427A57

// setSponsorLogoURL: ctor 427ACC, exec 427B3D -> +0x164, conv 427B8F

// setCommunityLogoURL: ctor 427C04, exec 427C75 -> +0x18C, conv 427CC7; tree method setField1D8

// setSvPunkBuster: ctor 427D3C, exec 427DFA -> +0x184, conv 427DAD

// setAutoBalanceTeam: ctor 427E28, exec 427EE6 -> +0x16C, conv 427E99

// setAutoRecordRounds: ctor 427F14, exec 427FD2 -> +0x174, conv 427F85

// setTeamRatio: ctor 427FF6, exec 4280B4 -> +0x17C, conv 428067

// setFriendlyFireWithMines: ctor 4280DB, exec 428199 -> +0x194, conv 42814C

// setCoopBotRatio: ctor 4281C7, exec 428285 -> +0x19C, conv 428238

// setCoopBotCount: ctor 4282AC, exec 42836A -> +0x1A4, conv 42831D

// setCoopBotDifficulty: ctor 42838E, exec 42844C -> +0x1AC, conv 4283FF

// setNoVehicles: ctor 428473, exec 428531 -> +0x1B4, conv 4284E4

// Compatibility alias of moduleGameConsoleObjects; do not register separately.
ConsoleObjectList& settingsConsoleObjects()
{
    return consoleBindingList(kSettingsConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !dedicated

// Client team-manager console bindings, registered once by ModuleGame.
// [INFERRED] Source placement and generated class names.
#include "../Core/BuildConfig.h"
#if !DEDICATED
#include "../Menu/IMenuTeamManager.h"
#include "../Core/ConsoleObjectMacro.h"
#include "Main/BF2ClientSeams.h"

namespace dice { namespace hfe {
namespace { namespace menu_team_console {

ConsoleObjects::ConsoleObjectList& bindingStorage()
{
    return consoleBindingList("menu.swiffHost");
}

// 8432A3 calls SetConsoleClassDefaults("MenuTeamManager",2,0), which lowercases
// only the initial character. All four rows are non-dynamic void methods.

class MenuTeamConsoleBinding : public ConsoleObjectBaseImpl {
protected:
    MenuTeamConsoleBinding(const char* function, int arity)
    {
        m_objectName = consoleDefaultName();
        m_functionName = function;
        m_isDynamic = false;
        m_type = 0;
        m_access = consoleDefaultAccess();
        m_category = consoleDefaultCategory();
        m_minNoArgs = arity;
        m_maxNoArgs = arity;
        m_returnType = "void";
        m_hasReturnValue = false;
        bindingStorage().push_back(this); // Retail appends before argument metadata.
    }
    void argument(int index, const char* type)
    {
        m_argTypes[index] = type;
    }
    void conversionFlags(int arity)
    {
        for (int i = 0; i < arity; ++i)
            m_argNeedsConversion[i] = std::string(m_argTypes[i]) == "std::string" ? 0 : -1;
    }
public:
    bool isObjectActive() const override { return g_menuTeamManager != nullptr; }
    std::string getReturnValueAsString() const override { return std::string(); }
    std::string getObjectDeltaAsString() const override { return "No Delta"; }
    bool objectHasRange() const override { return false; }
    std::pair<const void*, const void*> getObjectRange() const override
    { return std::pair<const void*, const void*>(nullptr, nullptr); }
    std::pair<std::string, std::string> getObjectRangeAsString() const override
    { return std::pair<std::string, std::string>(); }
    void checkObjectRange(bool) override {} //586B53 RET4
    bool objectHasBundledType() const override { return false; }
    std::string getObjectTypeDescription() const override { return ""; }
};

class AddTeamBinding : public MenuTeamConsoleBinding {
public:
    AddTeamBinding() : MenuTeamConsoleBinding("addTeam", 2)
    { argument(0, "std::string"); argument(1, "std::string"); conversionFlags(2); }
    void executeObjectMethod() override //copies argument0 before argument1
    {
        if (m_argCount != 2) return;
        const std::string name(*m_args[0]);
        const std::string path(*m_args[1]);
        m_hasReturnValue = false;
        static_cast<IMenuTeamManager*>(g_menuTeamManager)->addTeam(name, path);
    }
    void setArgFromString(int index, const std::string& value) override
    {
        BF2_CC_CONVERT(std::string, 1)
        BF2_CC_CONVERT(std::string, 2)
    }
};

class SetTeamIdBinding : public MenuTeamConsoleBinding {
public:
    SetTeamIdBinding() : MenuTeamConsoleBinding("setTeamId", 1)
    { argument(0, "int"); conversionFlags(1); }
    void executeObjectMethod() override
    {
        if (m_argCount != 1) return;
        const int id = BF2_CC_ARG(int, 0);
        m_hasReturnValue = false;
        static_cast<IMenuTeamManager*>(g_menuTeamManager)->setTeamId(id);
    }
    void setArgFromString(int index, const std::string& value) override
    { BF2_CC_CONVERT(int, 1) }
};

class AddKitBinding : public MenuTeamConsoleBinding {
public:
    AddKitBinding() : MenuTeamConsoleBinding("addKit", 1)
    { argument(0, "std::string"); conversionFlags(1); }
    void executeObjectMethod() override
    {
        if (m_argCount != 1) return;
        const std::string file(*m_args[0]);
        m_hasReturnValue = false;
        static_cast<IMenuTeamManager*>(g_menuTeamManager)->addKit(file);
    }
    void setArgFromString(int index, const std::string& value) override
    { BF2_CC_CONVERT(std::string, 1) }
};

class AddWeaponBinding : public MenuTeamConsoleBinding {
public:
    AddWeaponBinding() : MenuTeamConsoleBinding("addWeapon", 4)
    {
        argument(0, "std::string"); argument(1, "int");
        argument(2, "int"); argument(3, "int");
        conversionFlags(4);
    }
    void executeObjectMethod() override
    {
        if (m_argCount != 4) return;
        const std::string name(*m_args[0]);
        const int accuracy = BF2_CC_ARG(int, 2);
        const int rateOfFire = BF2_CC_ARG(int, 3);
        const int damageType = BF2_CC_ARG(int, 1);
        m_hasReturnValue = false;
        static_cast<IMenuTeamManager*>(g_menuTeamManager)->addWeapon(name, damageType, accuracy, rateOfFire);
    }
    void setArgFromString(int index, const std::string& value) override
    {
        BF2_CC_CONVERT(std::string, 1)
        BF2_CC_CONVERT(int, 2)
        BF2_CC_CONVERT(int, 3)
        BF2_CC_CONVERT(int, 4)
    }
};

// Static initialization order8432B7,8432CD,8432E3,8432F9. Do not add a lowercase
// addweapon alias: the one retail spelling already resolves case-insensitively.

} } // namespace

ConsoleObjects::ConsoleObjectList& menuTeamConsoleObjects() { return menu_team_console::bindingStorage(); }
void registerMenuTeamConsoleObjects()
{ mainConsoleObjects->registerConsoleObjects(menuTeamConsoleObjects()); }
void unregisterMenuTeamConsoleObjects()
{ mainConsoleObjects->unregisterConsoleObjects(menuTeamConsoleObjects()); }

} } // namespace dice::hfe
#endif // !dedicated

#if !DEDICATED
// BF2.exe CRT entries 0x00841837..0x00843759 precede the shared ELF rows.
namespace dice { namespace hfe {
BF2_CONSOLE_OBJECT("SwiffHost", 2, 0)
// BF2.exe constructor 0x4110C1, executor 0x41117F, gate 0x411970; initializer 0x841837.
// Dynamic integer property, host slots +0x290/+0x294, without clamping.
// BF2.exe 0x004110C1, 0x00411132, 0x0041117F, 0x00411970.
namespace { namespace swiff_host_console {
BF2_CONSOLE_PROPERTY_FN(serverBrowserFrameSkips, int, g_swiffHost != 0,
                         static_cast<ui::ISwiffHost*>(g_swiffHost)->getIntE94(),
                         static_cast<ui::ISwiffHost*>(g_swiffHost)->setIntE94, "menu.swiffHost")
} }
// Static initialization order follows BF2.exe 0x84184D..0x8418FD.
namespace { namespace swiff_host_console {
AddRankBinding addRankBinding;
} }
namespace { namespace swiff_host_console {
AddAwardBinding addAwardBinding;
} }
namespace { namespace swiff_host_console {
AddGameModeBinding addGameModeBinding;
} }
namespace { namespace swiff_host_console {
AddCreditBinding addCreditBinding;
} }
// BF2.exe constructor 0x411A71, executor 0x411AE2, initializer 0x8418A5: discard preloadTexture's bool.
// BF2.exe 0x00411A71, 0x00411AE2, 0x00411B24.
namespace { namespace swiff_host_console {
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(loadImage, loadImage, g_swiffHost != 0, std::string, "menu.swiffHost")
} }
namespace { namespace swiff_host_console {
SetScrollFadeSpeedBinding setScrollFadeSpeedBinding;
} }
namespace { namespace swiff_host_console {
SetScrollSpeedBinding setScrollSpeedBinding;
} }
// BF2.exe constructor 0x411D60, executor 0x411E1E, initializer 0x8418E7: required Boolean, void result.
// BF2.exe 0x00411D60, 0x00411DD1, 0x00411E1E.
namespace { namespace swiff_host_console {
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(enableScroller, static_cast<ui::ISwiffHost*>(g_swiffHost)->setFlagF10,
                                   g_swiffHost != 0, bool, "menu.swiffHost")
} }
namespace { namespace swiff_host_console {
SetScrollerRectBinding setScrollerRectBinding;
} }
BF2_CONSOLE_OBJECT("LocalProfile", 1, 0)
// BF2.exe 0x00412043, 0x004120C0, 0x00412137.
BF2_CONSOLE_PROPERTY_FN_VALUE(setName, std::string, g_localProfileManager != 0,
                        localProfiles()->getName(), consoleProfileSetName, kLocalProfileConsoleTag)
// BF2.exe 0x004121AC, 0x00412229, 0x004122A3.
BF2_CONSOLE_PROPERTY_FN_VALUE(setNick, std::string, g_localProfileManager != 0,
                        localProfiles()->getNick(), consoleProfileSetNick, kLocalProfileConsoleTag)
// BF2.exe 0x00412318, 0x00412395, 0x0041240F.
BF2_CONSOLE_PROPERTY_FN_VALUE(setGamespyNick, std::string, g_localProfileManager != 0,
                        localProfiles()->getGamespyNick(), consoleProfileSetGamespyNick, kLocalProfileConsoleTag)
// BF2.exe 0x00412484, 0x00412501, 0x0041250D, 0x00412587.
BF2_CONSOLE_PROPERTY_FN_VALUE(setEmail, std::string, g_localProfileManager != 0,
                        localProfiles()->getEmail(), consoleProfileSetEmail, kLocalProfileConsoleTag)
// BF2.exe 0x004125FC, 0x0041267C, 0x004126BD.
BF2_CONSOLE_PROPERTY_SETONLY_REQUIRED_VALUE(setPassword, std::string, g_localProfileManager != 0,
                                     consoleProfileSetPassword, kLocalProfileConsoleTag)
// BF2.exe 0x00412732, 0x004127A3, 0x004127F0.
BF2_CONSOLE_PROPERTY_FN(setNumTimesLoggedIn, int, g_localProfileManager != 0,
                        localProfiles()->getNumTimesLoggedIn(), consoleProfileSetNumTimesLoggedIn, kLocalProfileConsoleTag)
// BF2.exe constructor 0x412839, executor 0x41288C, gate 0x412501: the manager's +0x40 Boolean result.
// BF2.exe 0x00412839, 0x0041288C.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(save, localProfiles()->saveCurrentProfile, bool,
                                g_localProfileManager != 0, kLocalProfileConsoleTag)
// BF2.exe 0x412978 owns the four strings before dispatching +0xA4 by reference.
BF2_CONSOLE_METHOD_4_VALUE_ACTIVE(addDemoBookmark, consoleProfileAddDemoBookmark,
                     g_localProfileManager != 0,
                     std::string, std::string, std::string, std::string, kLocalProfileConsoleTag)
BF2_CONSOLE_METHOD_1_ACTIVE(setTotalPlayedTime, consoleProfileSetTotalPlayedTime,
                            g_localProfileManager != 0, float, kLocalProfileConsoleTag)
BF2_CONSOLE_OBJECT("AudioSettings", 2, 0)
// voipEnabled: ctor 412C7F, exec 412D3D (+0x38 / +0x3C), conv 412CF0 (>> bool), ret 7611C7
BF2_CONSOLE_PROPERTY(voipEnabled, bool, audioSettings(), setVoipEnabled, getVoipEnabled, kSettingsConsoleTag)
// voipPlaybackVolume: ctor 412D8E, exec 412E4C (+0x40 / +0x44), conv 412DFF (>> float), ret 51343E
BF2_CONSOLE_PROPERTY(voipPlaybackVolume, float, audioSettings(), setVoipPlaybackVolume, getVoipPlaybackVolume, kSettingsConsoleTag)
// voipCaptureVolume: ctor 412E95, exec 412F53 (+0x48 / +0x4C), conv 412F06, ret 51343E
BF2_CONSOLE_PROPERTY(voipCaptureVolume, float, audioSettings(), setVoipCaptureVolume, getVoipCaptureVolume, kSettingsConsoleTag)
// voipCaptureThreshold: ctor 412F9C, exec 413066 (+0x50 / +0x54), conv 413019, ret 51343E
BF2_CONSOLE_PROPERTY(voipCaptureThreshold, float, audioSettings(), setVoipCaptureThreshold, getVoipCaptureThreshold, kSettingsConsoleTag)
// voipBoostEnabled: ctor 4130AF, exec 41316D (+0x58 / +0x5C), conv 413120, ret 7611C7
BF2_CONSOLE_PROPERTY(voipBoostEnabled, bool, audioSettings(), setVoipBoostEnabled, getVoipBoostEnabled, kSettingsConsoleTag)
// voipUsePushToTalk: ctor 4131BE, exec 41327C (+0x60 / +0x64), conv 41322F, ret 7611C7
BF2_CONSOLE_PROPERTY(voipUsePushToTalk, bool, audioSettings(), setVoipUsePushToTalk, getVoipUsePushToTalk, kSettingsConsoleTag)
// provider: ctor 4132CD (constructs the +0xA4 string first), exec 41334A (+0x68 sret copy into +0xA4 /
// +0x6C by value), conv 4133D1 (dead string branch), ret 7709E2
BF2_CONSOLE_PROPERTY_FN_VALUE(provider, std::string, audioSettings() != 0,
    audioSettings()->getProvider(), audioSettings()->setProvider, kSettingsConsoleTag)
// soundQuality: ctor 413446, exec 4134C3 (+0x70 / +0x74), conv 41354A, ret 7709E2
BF2_CONSOLE_PROPERTY_FN_VALUE(soundQuality, std::string, audioSettings() != 0,
    audioSettings()->getSoundQuality(), audioSettings()->setSoundQuality, kSettingsConsoleTag)
// effectsVolume: ctor 4135BF, exec 41367D (+0x78 / +0x7C), conv 413630, ret 51343E
BF2_CONSOLE_PROPERTY(effectsVolume, float, audioSettings(), setEffectsVolume, getEffectsVolume, kSettingsConsoleTag)
// musicVolume: ctor 4136C6, exec 413784 (+0x80 / +0x84), conv 413737, ret 51343E
BF2_CONSOLE_PROPERTY(musicVolume, float, audioSettings(), setMusicVolume, getMusicVolume, kSettingsConsoleTag)
// helpVoiceVolume: ctor 4137D3, exec 413891 (+0x88 / +0x8C), conv 413844, ret 51343E
BF2_CONSOLE_PROPERTY(helpVoiceVolume, float, audioSettings(), setHelpVoiceVolume, getHelpVoiceVolume, kSettingsConsoleTag)
// englishOnlyVoices: ctor 4138E0, exec 41399E (+0x90 / +0x94), conv 413951, ret 7611C7
BF2_CONSOLE_PROPERTY(englishOnlyVoices, bool, audioSettings(), setEnglishOnlyVoices, getEnglishOnlyVoices, kSettingsConsoleTag)
// enableEAX: ctor 4139F5, exec 413AB3 (+0x98 / +0x9C), conv 413A66, ret 7611C7
BF2_CONSOLE_PROPERTY(enableEAX, bool, audioSettings(), setEnableEAX, getEnableEAX, kSettingsConsoleTag)
// alwaysAllowSystemOpenAL: ctor 413B0A, exec 413BC8 (+0xA8 / +0xAC), conv 413B7B, ret 7611C7
BF2_CONSOLE_PROPERTY(alwaysAllowSystemOpenAL, bool, audioSettings(), setAlwaysAllowSystemOpenAL, getAlwaysAllowSystemOpenAL, kSettingsConsoleTag)
// forceNumberOfVoices: ctor 413C1F, exec 413CDD (+0xB0 / +0xB4), conv 413C90 (>> int), ret 439A64
BF2_CONSOLE_PROPERTY(forceNumberOfVoices, int, audioSettings(), setForceNumberOfVoices, getForceNumberOfVoices, kSettingsConsoleTag)
BF2_CONSOLE_OBJECT("VideoSettings", 2, 0)
// setTerrainQuality: ctor 413D29, exec 413DE7 -> +0x44, conv 413D9A (>> int)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setTerrainQuality, videoSettings()->setTerrainQuality, ::dice::hfe::g_videoSettings != 0, int, kSettingsConsoleTag)
// setGeometryQuality: ctor 413E08, exec 413EC6 -> +0x4C, conv 413E79
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setGeometryQuality, videoSettings()->setGeometryQuality, ::dice::hfe::g_videoSettings != 0, int, kSettingsConsoleTag)
// setLightingQuality: ctor 413EE7, exec 413FA5 -> +0x54, conv 413F58
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setLightingQuality, videoSettings()->setLightingQuality, ::dice::hfe::g_videoSettings != 0, int, kSettingsConsoleTag)
// setDynamicLightingQuality: ctor 413FC6, exec 414084 -> +0x5C, conv 414037
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setDynamicLightingQuality, videoSettings()->setDynamicLightingQuality, ::dice::hfe::g_videoSettings != 0, int, kSettingsConsoleTag)
// setDynamicShadowsQuality: ctor 4140A5, exec 414163 -> +0x64, conv 414116
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setDynamicShadowsQuality, videoSettings()->setDynamicShadowsQuality, ::dice::hfe::g_videoSettings != 0, int, kSettingsConsoleTag)
// setEffectsQuality: ctor 414184, exec 414242 -> +0x6C, conv 4141F5
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setEffectsQuality, videoSettings()->setEffectsQuality, ::dice::hfe::g_videoSettings != 0, int, kSettingsConsoleTag)
// setTextureQuality: ctor 414263, exec 414321 -> +0x74, conv 4142D4
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setTextureQuality, videoSettings()->setTextureQuality, ::dice::hfe::g_videoSettings != 0, int, kSettingsConsoleTag)
// setTextureFilteringQuality: ctor 414342, exec 414400 -> +0x7C, conv 4143B3
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setTextureFilteringQuality, videoSettings()->setTextureFilteringQuality, ::dice::hfe::g_videoSettings != 0, int, kSettingsConsoleTag)
// setResolution: ctor 414421, exec 41449E -> +0x84 (by value), conv 4144F0 (dead string branch)
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setResolution, videoSettings()->setResolution, ::dice::hfe::g_videoSettings != 0, std::string, kSettingsConsoleTag)
// setAntialiasing: ctor 414565, exec 4145D6 -> +0x8C (by value), conv 414628
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setAntialiasing, videoSettings()->setAntialiasing, ::dice::hfe::g_videoSettings != 0, std::string, kSettingsConsoleTag)
// setViewDistanceScale: ctor 41469D, exec 41475B -> +0x94, conv 41470E (>> float)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setViewDistanceScale, videoSettings()->setViewDistanceScale, ::dice::hfe::g_videoSettings != 0, float, kSettingsConsoleTag)
// setVideoOptionScheme: ctor 414782, exec 414840 -> +0xDC, conv 4147F3
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setVideoOptionScheme, videoSettings()->setVideoOptionScheme, ::dice::hfe::g_videoSettings != 0, int, kSettingsConsoleTag)
BF2_CONSOLE_OBJECT("GeneralSettings", 2, 0)
// Adds a new favourite, optionally queries it through the movie host, and removes it from history.
// Existing favourites are ignored.
// PE 414913: copy address and name around the port read before publishing the void result.
BF2_CONSOLE_METHOD_3_VALUE_ACTIVE(addFavouriteServer, generalSettings()->addFavouriteServer, ::dice::hfe::g_generalSettings != 0, std::string, int, std::string, kSettingsConsoleTag)
// Restores a saved history row using its persisted play count, then queries the browser history list.
BF2_CONSOLE_METHOD_4_VALUE_ACTIVE(addServerHistory, generalSettings()->addServerHistory, ::dice::hfe::g_generalSettings != 0, std::string, int, std::string, int, kSettingsConsoleTag)
// setPlayedVOHelp "<name>" - ctor 414CFC, exec 414D6D -> +0x114(const std::string&) (the ONE string row
// here passing a reference to its temporary, not a by-value copy), conv 414DAF.
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setPlayedVOHelp, generalSettings()->setPlayedVOHelp, ::dice::hfe::g_generalSettings != 0, std::string, kSettingsConsoleTag)
// setSortKey: ctor 414E24, exec 414E95 -> +0x2C (by value), conv 414EE4
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setSortKey, generalSettings()->setSortKey, ::dice::hfe::g_generalSettings != 0, std::string, kSettingsConsoleTag)
// setSortOrder: ctor 414F59, exec 415017 -> +0x34, conv 414FCA (>> int)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setSortOrder, generalSettings()->setSortOrder, ::dice::hfe::g_generalSettings != 0, int, kSettingsConsoleTag)
// setNumRoundsPlayed: ctor 415038, exec 4150F6 -> +0x3C, conv 4150A9
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setNumRoundsPlayed, generalSettings()->setNumRoundsPlayed, ::dice::hfe::g_generalSettings != 0, int, kSettingsConsoleTag)
// setServerFilter: ctor 415117, exec 415188 -> +0x44 (by value), conv 4151D7
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setServerFilter, generalSettings()->setServerFilter, ::dice::hfe::g_generalSettings != 0, std::string, kSettingsConsoleTag)
// setHUDTransparency: ctor 41524C, exec 41530A -> +0x4C, conv 4152BD (>> float)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setHUDTransparency, generalSettings()->setHUDTransparency, ::dice::hfe::g_generalSettings != 0, float, kSettingsConsoleTag)
// setCrosshairColor r g b a - ctor 41532E (min 4 / max 4, four ints), exec 4154E9 -> +0x54(r, g, b, a),
// conv 4153F2
BF2_CONSOLE_METHOD_4_STATIC_ACTIVE(setCrosshairColor, generalSettings()->setCrosshairColor, ::dice::hfe::g_generalSettings != 0, int, int, int, int, kSettingsConsoleTag)
// setBuddytagColor r g b - ctor 415522 (min 3 / max 3), exec 415689 -> +0x5C(r, g, b), conv 4155CA
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setBuddytagColor, generalSettings()->setBuddytagColor, ::dice::hfe::g_generalSettings != 0, int, int, int, kSettingsConsoleTag)
// setSquadtagColor r g b - ctor 4156BA, exec 415821 -> +0x64(r, g, b), conv 415762
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setSquadtagColor, generalSettings()->setSquadtagColor, ::dice::hfe::g_generalSettings != 0, int, int, int, kSettingsConsoleTag)
// setMinimapRotate: ctor 415852, exec 415910 -> +0x6C, conv 4158C3 (>> bool)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setMinimapRotate, generalSettings()->setMinimapRotate, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
// setMinimapTransparency: ctor 41593B, exec 415A05 -> +0x74, conv 4159B8
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setMinimapTransparency, generalSettings()->setMinimapTransparency, ::dice::hfe::g_generalSettings != 0, float, kSettingsConsoleTag)
// setViewIntroMovie: ctor 415A29, exec 415AE7 -> +0x7C, conv 415A9A
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setViewIntroMovie, generalSettings()->setViewIntroMovie, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
// setOutOfVoting: ctor 415B12, exec 415BD0 -> +0x84, conv 415B83
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setOutOfVoting, generalSettings()->setOutOfVoting, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
// setBFTVSaveDirectory: ctor 415BFE, exec 415C6F -> +0x8C (by value), conv 415CC1
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setBFTVSaveDirectory, generalSettings()->setBFTVSaveDirectory, ::dice::hfe::g_generalSettings != 0, std::string, kSettingsConsoleTag)
// setConfirmQuit: ctor 415D36, exec 415DF4 -> +0x94, conv 415DA7
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setConfirmQuit, generalSettings()->setConfirmQuit, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
// setMapIconAlphaTransparency: ctor 415E22, exec 415EE0 -> +0x9C, conv 415E93
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setMapIconAlphaTransparency, generalSettings()->setMapIconAlphaTransparency, ::dice::hfe::g_generalSettings != 0, float, kSettingsConsoleTag)
// setUseAdvancedServerBrowser: ctor 415F07, exec 415FC5 -> +0xA4, conv 415F78
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setUseAdvancedServerBrowser, generalSettings()->setUseAdvancedServerBrowser, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
// setUseBots: ctor 415FF3, exec 4160B1 -> +0xAC, conv 416064
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setUseBots, generalSettings()->setUseBots, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
// setMaxBots: ctor 4160DF, exec 41619D -> +0xB4, conv 416150
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setMaxBots, generalSettings()->setMaxBots, ::dice::hfe::g_generalSettings != 0, int, kSettingsConsoleTag)
// setMaxBotsIncludeHumans: ctor 4161C1, exec 41627F -> +0xBC, conv 416232
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setMaxBotsIncludeHumans, generalSettings()->setMaxBotsIncludeHumans, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
// setBotSkill: ctor 4162AD, exec 41636B -> +0xC4, conv 41631E
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setBotSkill, generalSettings()->setBotSkill, ::dice::hfe::g_generalSettings != 0, float, kSettingsConsoleTag)
// setAllowPunkBuster: ctor 416392, exec 416450 -> +0xD4, conv 416403
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAllowPunkBuster, generalSettings()->setAllowPunkBuster, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
// setItemSelectionReverseItems: ctor 41647E, exec 41653C -> +0xDC, conv 4164EF
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setItemSelectionReverseItems, generalSettings()->setItemSelectionReverseItems, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
// setToggleFilters: ctor 41656A, exec 416628 -> +0x108 (the whole mask), conv 4165DB
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setToggleFilters, generalSettings()->setToggleFilters, ::dice::hfe::g_generalSettings != 0, int, kSettingsConsoleTag)
// setAutoReload: ctor 41664C, exec 41670A -> +0xE4, conv 4166BD
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAutoReload, generalSettings()->setAutoReload, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
// setAutoReady: ctor 416738, exec 4167F6 -> +0xFC, conv 4167A9
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAutoReady, generalSettings()->setAutoReady, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
// setConnectionType: ctor 416824, exec 4168E2 -> +0x104, conv 416895
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setConnectionType, generalSettings()->setConnectionType, ::dice::hfe::g_generalSettings != 0, int, kSettingsConsoleTag)
// setLCDDisplayModes: ctor 416906 (name 0x883E84 stored at 0x416913, return type "void" 0x881214 at
// +0x4C by 0x416943), exec 4169C4 -> +0x160, conv 416977
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setLCDDisplayModes, generalSettings()->setLCDDisplayModes, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
BF2_CONSOLE_OBJECT("GeneralSettings", 1, 0)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setShowTutorialMessages, static_cast<GeneralSettings*>(generalSettings())->setShowTutorialMessages, ::dice::hfe::g_generalSettings != 0, bool, kSettingsConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(getShowTutorialMessages, static_cast<GeneralSettings*>(generalSettings())->getShowTutorialMessages, bool, ::dice::hfe::g_generalSettings != 0, kSettingsConsoleTag)
BF2_CONSOLE_OBJECT("HapticSettings", 1, 0)
// load: ctor 4169F2, exec 416A45 -> +0x28, conv 57DD1F; tree method reloadCurrentProfileFile
BF2_CONSOLE_METHOD_0_RET_ACTIVE(load, hapticSettings()->reloadCurrentProfileFile, bool, ::dice::hfe::g_hapticSettings != 0, kSettingsConsoleTag)
// setForceCapX: ctor 416A6D, exec 416B2B -> +0x30, conv 416ADE
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setForceCapX, hapticSettings()->setForceCapX, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setForceCapY: ctor 416B4F, exec 416C0D -> +0x38, conv 416BC0
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setForceCapY, hapticSettings()->setForceCapY, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setForceCapZ: ctor 416C31, exec 416CEF -> +0x40, conv 416CA2
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setForceCapZ, hapticSettings()->setForceCapZ, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setControlBoxLength: ctor 416D13, exec 416E7A -> +0x48, conv 416DBB
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setControlBoxLength, hapticSettings()->setControlBoxLength, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setControlBoxStiffness: ctor 416EB2, exec 417019 -> +0x50, conv 416F5A
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setControlBoxStiffness, hapticSettings()->setControlBoxStiffness, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setControlBoxLengthSOLDIER: ctor 417051, exec 4171B8 -> +0x58, conv 4170F9
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setControlBoxLengthSOLDIER, hapticSettings()->setControlBoxLengthSOLDIER, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setControlBoxStiffnessSOLDIER: ctor 4171F0, exec 417357 -> +0x60, conv 417298
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setControlBoxStiffnessSOLDIER, hapticSettings()->setControlBoxStiffnessSOLDIER, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setControlBoxLengthLAND: ctor 41738F, exec 4174F6 -> +0x88, conv 417437
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setControlBoxLengthLAND, hapticSettings()->setControlBoxLengthLAND, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setControlBoxStiffnessLAND: ctor 417531, exec 417698 -> +0x90, conv 4175D9
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setControlBoxStiffnessLAND, hapticSettings()->setControlBoxStiffnessLAND, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setControlBoxLengthAIR: ctor 4176D3, exec 41783A -> +0x68, conv 41777B
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setControlBoxLengthAIR, hapticSettings()->setControlBoxLengthAIR, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setControlBoxStiffnessAIR: ctor 417872, exec 4179D9 -> +0x70, conv 41791A
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setControlBoxStiffnessAIR, hapticSettings()->setControlBoxStiffnessAIR, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setControlBoxLengthHELI: ctor 417A11, exec 417B78 -> +0x78, conv 417AB9
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setControlBoxLengthHELI, hapticSettings()->setControlBoxLengthHELI, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setControlBoxStiffnessHELI: ctor 417BB0, exec 417D17 -> +0x80, conv 417C58
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setControlBoxStiffnessHELI, hapticSettings()->setControlBoxStiffnessHELI, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setControlBoxLengthSEA: ctor 417D52, exec 417EB9 -> +0x98, conv 417DFA
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setControlBoxLengthSEA, hapticSettings()->setControlBoxLengthSEA, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setControlBoxStiffnessSEA: ctor 417EF4, exec 41805B -> +0xA0, conv 417F9C
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setControlBoxStiffnessSEA, hapticSettings()->setControlBoxStiffnessSEA, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setAimSensitivity: ctor 418096, exec 4181FD -> +0xA8, conv 41813E
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setAimSensitivity, hapticSettings()->setAimSensitivity, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setAimSensitivityLength: ctor 418238, exec 41839F -> +0xB0, conv 4182E0
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setAimSensitivityLength, hapticSettings()->setAimSensitivityLength, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setTurnSensitivity: ctor 4183DA, exec 41854D -> +0xB8, conv 41848E
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setTurnSensitivity, hapticSettings()->setTurnSensitivity, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setAimSensitivitySOLDIER: ctor 418588, exec 4186EF -> +0xC0, conv 418630
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setAimSensitivitySOLDIER, hapticSettings()->setAimSensitivitySOLDIER, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setAimSensitivityLengthSOLDIER: ctor 41872A, exec 418891 -> +0xC8, conv 4187D2
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setAimSensitivityLengthSOLDIER, hapticSettings()->setAimSensitivityLengthSOLDIER, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setTurnSensitivitySOLDIER: ctor 4188CC, exec 418A33 -> +0xD0, conv 418974
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setTurnSensitivitySOLDIER, hapticSettings()->setTurnSensitivitySOLDIER, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setAimSensitivityLAND: ctor 418A6E, exec 418BD5 -> +0x108, conv 418B16
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setAimSensitivityLAND, hapticSettings()->setAimSensitivityLAND, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setAimSensitivityLengthLAND: ctor 418C10, exec 418D77 -> +0x110, conv 418CB8
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setAimSensitivityLengthLAND, hapticSettings()->setAimSensitivityLengthLAND, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setTurnSensitivityLAND: ctor 418DB2, exec 418F19 -> +0x118, conv 418E5A
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setTurnSensitivityLAND, hapticSettings()->setTurnSensitivityLAND, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setAimSensitivityAIR: ctor 418F54, exec 4190BB -> +0xD8, conv 418FFC
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setAimSensitivityAIR, hapticSettings()->setAimSensitivityAIR, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setAimSensitivityLengthAIR: ctor 4190F6, exec 41925D -> +0xE0, conv 41919E
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setAimSensitivityLengthAIR, hapticSettings()->setAimSensitivityLengthAIR, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setTurnSensitivityAIR: ctor 419298, exec 4193FF -> +0xE8, conv 419340
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setTurnSensitivityAIR, hapticSettings()->setTurnSensitivityAIR, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setAimSensitivityHELI: ctor 41943A, exec 4195A1 -> +0xF0, conv 4194E2
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setAimSensitivityHELI, hapticSettings()->setAimSensitivityHELI, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setAimSensitivityLengthHELI: ctor 4195DC, exec 419743 -> +0xF8, conv 419684
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setAimSensitivityLengthHELI, hapticSettings()->setAimSensitivityLengthHELI, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setTurnSensitivityHELI: ctor 41977E, exec 4198E5 -> +0x100, conv 419826
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setTurnSensitivityHELI, hapticSettings()->setTurnSensitivityHELI, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setAimSensitivitySEA: ctor 419920, exec 419A87 -> +0x120, conv 4199C8
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setAimSensitivitySEA, hapticSettings()->setAimSensitivitySEA, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setAimSensitivityLengthSEA: ctor 419AC2, exec 419C29 -> +0x128, conv 419B6A
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setAimSensitivityLengthSEA, hapticSettings()->setAimSensitivityLengthSEA, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setTurnSensitivitySEA: ctor 419C64, exec 419DCB -> +0x130, conv 419D0C
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setTurnSensitivitySEA, hapticSettings()->setTurnSensitivitySEA, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setPhysicsSOLDIERScale: ctor 419E06, exec 419F6D -> +0x138, conv 419EAE
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setPhysicsSOLDIERScale, hapticSettings()->setPhysicsSOLDIERScale, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setPhysicsSOLDIERScaleXLow: ctor 419FA8, exec 41A066 -> +0x140, conv 41A019
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERScaleXLow, hapticSettings()->setPhysicsSOLDIERScaleXLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSOLDIERScaleYLow: ctor 41A08D, exec 41A14B -> +0x148, conv 41A0FE
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERScaleYLow, hapticSettings()->setPhysicsSOLDIERScaleYLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSOLDIERScaleZLow: ctor 41A172, exec 41A230 -> +0x150, conv 41A1E3
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERScaleZLow, hapticSettings()->setPhysicsSOLDIERScaleZLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSOLDIERTransitionValueMed: ctor 41A257, exec 41A315 -> +0x190, conv 41A2C8
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERTransitionValueMed, hapticSettings()->setPhysicsSOLDIERTransitionValueMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSOLDIERScaleXMed: ctor 41A33C, exec 41A3FA -> +0x158, conv 41A3AD
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERScaleXMed, hapticSettings()->setPhysicsSOLDIERScaleXMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSOLDIERScaleYMed: ctor 41A421, exec 41A4DF -> +0x160, conv 41A492
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERScaleYMed, hapticSettings()->setPhysicsSOLDIERScaleYMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSOLDIERScaleZMed: ctor 41A506, exec 41A5C4 -> +0x168, conv 41A577
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERScaleZMed, hapticSettings()->setPhysicsSOLDIERScaleZMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSOLDIERTransitionValueHigh: ctor 41A5EB, exec 41A6A9 -> +0x198, conv 41A65C
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERTransitionValueHigh, hapticSettings()->setPhysicsSOLDIERTransitionValueHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSOLDIERScaleXHigh: ctor 41A6D0, exec 41A78E -> +0x170, conv 41A741
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERScaleXHigh, hapticSettings()->setPhysicsSOLDIERScaleXHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSOLDIERScaleYHigh: ctor 41A7B5, exec 41A873 -> +0x178, conv 41A826
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERScaleYHigh, hapticSettings()->setPhysicsSOLDIERScaleYHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSOLDIERScaleZHigh: ctor 41A89A, exec 41A958 -> +0x180, conv 41A90B
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERScaleZHigh, hapticSettings()->setPhysicsSOLDIERScaleZHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSOLDIERSmoothTimeXLow: ctor 41A97F, exec 41AA3D -> +0x1B8, conv 41A9F0
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERSmoothTimeXLow, hapticSettings()->setPhysicsSOLDIERSmoothTimeXLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSOLDIERSmoothTimeYLow: ctor 41AA61, exec 41AB1F -> +0x1C0, conv 41AAD2
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERSmoothTimeYLow, hapticSettings()->setPhysicsSOLDIERSmoothTimeYLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSOLDIERSmoothTimeZLow: ctor 41AB43, exec 41AC01 -> +0x1C8, conv 41ABB4
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERSmoothTimeZLow, hapticSettings()->setPhysicsSOLDIERSmoothTimeZLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSOLDIERSmoothTimeXMed: ctor 41AC25, exec 41ACE3 -> +0x1D0, conv 41AC96
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERSmoothTimeXMed, hapticSettings()->setPhysicsSOLDIERSmoothTimeXMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSOLDIERSmoothTimeYMed: ctor 41AD07, exec 41ADC5 -> +0x1D8, conv 41AD78
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERSmoothTimeYMed, hapticSettings()->setPhysicsSOLDIERSmoothTimeYMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSOLDIERSmoothTimeZMed: ctor 41ADE9, exec 41AEA7 -> +0x1E0, conv 41AE5A
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERSmoothTimeZMed, hapticSettings()->setPhysicsSOLDIERSmoothTimeZMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSOLDIERSmoothTimeXHigh: ctor 41AECB, exec 41AF89 -> +0x1E8, conv 41AF3C
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERSmoothTimeXHigh, hapticSettings()->setPhysicsSOLDIERSmoothTimeXHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSOLDIERSmoothTimeYHigh: ctor 41AFAD, exec 41B06B -> +0x1F0, conv 41B01E
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERSmoothTimeYHigh, hapticSettings()->setPhysicsSOLDIERSmoothTimeYHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSOLDIERSmoothTimeZHigh: ctor 41B08F, exec 41B14D -> +0x1F8, conv 41B100
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSOLDIERSmoothTimeZHigh, hapticSettings()->setPhysicsSOLDIERSmoothTimeZHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsLANDScale: ctor 41B171, exec 41B2D8 -> +0x200, conv 41B219
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setPhysicsLANDScale, hapticSettings()->setPhysicsLANDScale, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setPhysicsLANDScaleXLow: ctor 41B313, exec 41B3D1 -> +0x208, conv 41B384
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDScaleXLow, hapticSettings()->setPhysicsLANDScaleXLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsLANDScaleYLow: ctor 41B3F8, exec 41B4B6 -> +0x210, conv 41B469
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDScaleYLow, hapticSettings()->setPhysicsLANDScaleYLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsLANDScaleZLow: ctor 41B4DD, exec 41B59B -> +0x218, conv 41B54E
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDScaleZLow, hapticSettings()->setPhysicsLANDScaleZLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsLANDTransitionValueMed: ctor 41B5C2, exec 41B680 -> +0x258, conv 41B633
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDTransitionValueMed, hapticSettings()->setPhysicsLANDTransitionValueMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsLANDScaleXMed: ctor 41B6A7, exec 41B765 -> +0x220, conv 41B718
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDScaleXMed, hapticSettings()->setPhysicsLANDScaleXMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsLANDScaleYMed: ctor 41B78C, exec 41B84A -> +0x228, conv 41B7FD
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDScaleYMed, hapticSettings()->setPhysicsLANDScaleYMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsLANDScaleZMed: ctor 41B871, exec 41B92F -> +0x230, conv 41B8E2
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDScaleZMed, hapticSettings()->setPhysicsLANDScaleZMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsLANDTransitionValueHigh: ctor 41B956, exec 41BA14 -> +0x260, conv 41B9C7
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDTransitionValueHigh, hapticSettings()->setPhysicsLANDTransitionValueHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsLANDScaleXHigh: ctor 41BA3B, exec 41BAF9 -> +0x238, conv 41BAAC
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDScaleXHigh, hapticSettings()->setPhysicsLANDScaleXHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsLANDScaleYHigh: ctor 41BB20, exec 41BBDE -> +0x240, conv 41BB91
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDScaleYHigh, hapticSettings()->setPhysicsLANDScaleYHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsLANDScaleZHigh: ctor 41BC05, exec 41BCD6 -> +0x248, conv 41BC89
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDScaleZHigh, hapticSettings()->setPhysicsLANDScaleZHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsLANDSmoothTimeXLow: ctor 41BCFD, exec 41BDBB -> +0x280, conv 41BD6E
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDSmoothTimeXLow, hapticSettings()->setPhysicsLANDSmoothTimeXLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsLANDSmoothTimeYLow: ctor 41BDDF, exec 41BE9D -> +0x288, conv 41BE50
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDSmoothTimeYLow, hapticSettings()->setPhysicsLANDSmoothTimeYLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsLANDSmoothTimeZLow: ctor 41BEC1, exec 41BF7F -> +0x290, conv 41BF32
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDSmoothTimeZLow, hapticSettings()->setPhysicsLANDSmoothTimeZLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsLANDSmoothTimeXMed: ctor 41BFA3, exec 41C061 -> +0x298, conv 41C014
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDSmoothTimeXMed, hapticSettings()->setPhysicsLANDSmoothTimeXMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsLANDSmoothTimeYMed: ctor 41C085, exec 41C143 -> +0x2A0, conv 41C0F6
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDSmoothTimeYMed, hapticSettings()->setPhysicsLANDSmoothTimeYMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsLANDSmoothTimeZMed: ctor 41C167, exec 41C225 -> +0x2A8, conv 41C1D8
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDSmoothTimeZMed, hapticSettings()->setPhysicsLANDSmoothTimeZMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsLANDSmoothTimeXHigh: ctor 41C249, exec 41C307 -> +0x2B0, conv 41C2BA
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDSmoothTimeXHigh, hapticSettings()->setPhysicsLANDSmoothTimeXHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsLANDSmoothTimeYHigh: ctor 41C32B, exec 41C3E9 -> +0x2B8, conv 41C39C
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDSmoothTimeYHigh, hapticSettings()->setPhysicsLANDSmoothTimeYHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsLANDSmoothTimeZHigh: ctor 41C40D, exec 41C4CB -> +0x2C0, conv 41C47E
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsLANDSmoothTimeZHigh, hapticSettings()->setPhysicsLANDSmoothTimeZHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsAIRScale: ctor 41C4EF, exec 41C656 -> +0x2C8, conv 41C597
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setPhysicsAIRScale, hapticSettings()->setPhysicsAIRScale, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setPhysicsAIRScaleXLow: ctor 41C691, exec 41C74F -> +0x2D0, conv 41C702
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRScaleXLow, hapticSettings()->setPhysicsAIRScaleXLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsAIRScaleYLow: ctor 41C776, exec 41C834 -> +0x2D8, conv 41C7E7
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRScaleYLow, hapticSettings()->setPhysicsAIRScaleYLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsAIRScaleZLow: ctor 41C85B, exec 41C919 -> +0x2E0, conv 41C8CC
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRScaleZLow, hapticSettings()->setPhysicsAIRScaleZLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsAIRTransitionValueMed: ctor 41C940, exec 41C9FE -> +0x320, conv 41C9B1
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRTransitionValueMed, hapticSettings()->setPhysicsAIRTransitionValueMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsAIRScaleXMed: ctor 41CA25, exec 41CAE3 -> +0x2E8, conv 41CA96
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRScaleXMed, hapticSettings()->setPhysicsAIRScaleXMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsAIRScaleYMed: ctor 41CB0A, exec 41CBC8 -> +0x2F0, conv 41CB7B
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRScaleYMed, hapticSettings()->setPhysicsAIRScaleYMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsAIRScaleZMed: ctor 41CBEF, exec 41CCAD -> +0x2F8, conv 41CC60
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRScaleZMed, hapticSettings()->setPhysicsAIRScaleZMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsAIRTransitionValueHigh: ctor 41CCD4, exec 41CD92 -> +0x328, conv 41CD45
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRTransitionValueHigh, hapticSettings()->setPhysicsAIRTransitionValueHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsAIRScaleXHigh: ctor 41CDB9, exec 41CE77 -> +0x300, conv 41CE2A
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRScaleXHigh, hapticSettings()->setPhysicsAIRScaleXHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsAIRScaleYHigh: ctor 41CE9E, exec 41CF5C -> +0x308, conv 41CF0F
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRScaleYHigh, hapticSettings()->setPhysicsAIRScaleYHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsAIRScaleZHigh: ctor 41CF83, exec 41D041 -> +0x310, conv 41CFF4
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRScaleZHigh, hapticSettings()->setPhysicsAIRScaleZHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsAIRSmoothTimeXLow: ctor 41D068, exec 41D126 -> +0x348, conv 41D0D9
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRSmoothTimeXLow, hapticSettings()->setPhysicsAIRSmoothTimeXLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsAIRSmoothTimeYLow: ctor 41D14A, exec 41D208 -> +0x350, conv 41D1BB
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRSmoothTimeYLow, hapticSettings()->setPhysicsAIRSmoothTimeYLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsAIRSmoothTimeZLow: ctor 41D22C, exec 41D2EA -> +0x358, conv 41D29D
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRSmoothTimeZLow, hapticSettings()->setPhysicsAIRSmoothTimeZLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsAIRSmoothTimeXMed: ctor 41D30E, exec 41D3CC -> +0x360, conv 41D37F
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRSmoothTimeXMed, hapticSettings()->setPhysicsAIRSmoothTimeXMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsAIRSmoothTimeYMed: ctor 41D3F0, exec 41D4AE -> +0x368, conv 41D461
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRSmoothTimeYMed, hapticSettings()->setPhysicsAIRSmoothTimeYMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsAIRSmoothTimeZMed: ctor 41D4D2, exec 41D590 -> +0x370, conv 41D543
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRSmoothTimeZMed, hapticSettings()->setPhysicsAIRSmoothTimeZMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsAIRSmoothTimeXHigh: ctor 41D5B4, exec 41D672 -> +0x378, conv 41D625
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRSmoothTimeXHigh, hapticSettings()->setPhysicsAIRSmoothTimeXHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsAIRSmoothTimeYHigh: ctor 41D696, exec 41D754 -> +0x380, conv 41D707
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRSmoothTimeYHigh, hapticSettings()->setPhysicsAIRSmoothTimeYHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsAIRSmoothTimeZHigh: ctor 41D778, exec 41D836 -> +0x388, conv 41D7E9
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsAIRSmoothTimeZHigh, hapticSettings()->setPhysicsAIRSmoothTimeZHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsHELIScale: ctor 41D85A, exec 41D9C1 -> +0x390, conv 41D902
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setPhysicsHELIScale, hapticSettings()->setPhysicsHELIScale, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setPhysicsHELIScaleXLow: ctor 41D9FC, exec 41DABA -> +0x398, conv 41DA6D
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELIScaleXLow, hapticSettings()->setPhysicsHELIScaleXLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsHELIScaleYLow: ctor 41DAE1, exec 41DB9F -> +0x3A0, conv 41DB52
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELIScaleYLow, hapticSettings()->setPhysicsHELIScaleYLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsHELIScaleZLow: ctor 41DBC6, exec 41DC84 -> +0x3A8, conv 41DC37
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELIScaleZLow, hapticSettings()->setPhysicsHELIScaleZLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsHELITransitionValueMed: ctor 41DCAB, exec 41DD69 -> +0x3E8, conv 41DD1C
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELITransitionValueMed, hapticSettings()->setPhysicsHELITransitionValueMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsHELIScaleXMed: ctor 41DD90, exec 41DE4E -> +0x3B0, conv 41DE01
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELIScaleXMed, hapticSettings()->setPhysicsHELIScaleXMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsHELIScaleYMed: ctor 41DE75, exec 41DF33 -> +0x3B8, conv 41DEE6
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELIScaleYMed, hapticSettings()->setPhysicsHELIScaleYMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsHELIScaleZMed: ctor 41DF5A, exec 41E018 -> +0x3C0, conv 41DFCB
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELIScaleZMed, hapticSettings()->setPhysicsHELIScaleZMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsHELITransitionValueHigh: ctor 41E03F, exec 41E0FD -> +0x3F0, conv 41E0B0
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELITransitionValueHigh, hapticSettings()->setPhysicsHELITransitionValueHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsHELIScaleXHigh: ctor 41E124, exec 41E1E2 -> +0x3C8, conv 41E195
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELIScaleXHigh, hapticSettings()->setPhysicsHELIScaleXHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsHELIScaleYHigh: ctor 41E209, exec 41E2C7 -> +0x3D0, conv 41E27A
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELIScaleYHigh, hapticSettings()->setPhysicsHELIScaleYHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsHELIScaleZHigh: ctor 41E2EE, exec 41E3AC -> +0x3D8, conv 41E35F
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELIScaleZHigh, hapticSettings()->setPhysicsHELIScaleZHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsHELISmoothTimeXLow: ctor 41E3D3, exec 41E491 -> +0x410, conv 41E444
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELISmoothTimeXLow, hapticSettings()->setPhysicsHELISmoothTimeXLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsHELISmoothTimeYLow: ctor 41E4B5, exec 41E573 -> +0x418, conv 41E526
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELISmoothTimeYLow, hapticSettings()->setPhysicsHELISmoothTimeYLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsHELISmoothTimeZLow: ctor 41E597, exec 41E655 -> +0x420, conv 41E608
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELISmoothTimeZLow, hapticSettings()->setPhysicsHELISmoothTimeZLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsHELISmoothTimeXMed: ctor 41E679, exec 41E737 -> +0x428, conv 41E6EA
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELISmoothTimeXMed, hapticSettings()->setPhysicsHELISmoothTimeXMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsHELISmoothTimeYMed: ctor 41E75B, exec 41E819 -> +0x430, conv 41E7CC
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELISmoothTimeYMed, hapticSettings()->setPhysicsHELISmoothTimeYMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsHELISmoothTimeZMed: ctor 41E83D, exec 41E8FB -> +0x438, conv 41E8AE
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELISmoothTimeZMed, hapticSettings()->setPhysicsHELISmoothTimeZMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsHELISmoothTimeXHigh: ctor 41E91F, exec 41E9DD -> +0x440, conv 41E990
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELISmoothTimeXHigh, hapticSettings()->setPhysicsHELISmoothTimeXHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsHELISmoothTimeYHigh: ctor 41EA01, exec 41EABF -> +0x448, conv 41EA72
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELISmoothTimeYHigh, hapticSettings()->setPhysicsHELISmoothTimeYHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsHELISmoothTimeZHigh: ctor 41EAE3, exec 41EBA1 -> +0x450, conv 41EB54
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsHELISmoothTimeZHigh, hapticSettings()->setPhysicsHELISmoothTimeZHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSEAScale: ctor 41EBC5, exec 41ED2C -> +0x458, conv 41EC6D
BF2_CONSOLE_METHOD_3_STATIC_ACTIVE(setPhysicsSEAScale, hapticSettings()->setPhysicsSEAScale, ::dice::hfe::g_hapticSettings != 0, float, float, float, kSettingsConsoleTag)
// setPhysicsSEAScaleXLow: ctor 41ED67, exec 41EE25 -> +0x460, conv 41EDD8
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEAScaleXLow, hapticSettings()->setPhysicsSEAScaleXLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSEAScaleYLow: ctor 41EE4C, exec 41EF0A -> +0x468, conv 41EEBD
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEAScaleYLow, hapticSettings()->setPhysicsSEAScaleYLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSEAScaleZLow: ctor 41EF31, exec 41EFEF -> +0x470, conv 41EFA2
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEAScaleZLow, hapticSettings()->setPhysicsSEAScaleZLow, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSEATransitionValueMed: ctor 41F016, exec 41F0D4 -> +0x4B0, conv 41F087
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEATransitionValueMed, hapticSettings()->setPhysicsSEATransitionValueMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSEAScaleXMed: ctor 41F0FB, exec 41F1B9 -> +0x478, conv 41F16C
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEAScaleXMed, hapticSettings()->setPhysicsSEAScaleXMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSEAScaleYMed: ctor 41F1E0, exec 41F29E -> +0x480, conv 41F251
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEAScaleYMed, hapticSettings()->setPhysicsSEAScaleYMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSEAScaleZMed: ctor 41F2C5, exec 41F383 -> +0x488, conv 41F336
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEAScaleZMed, hapticSettings()->setPhysicsSEAScaleZMed, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSEATransitionValueHigh: ctor 41F3AA, exec 41F468 -> +0x4B8, conv 41F41B
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEATransitionValueHigh, hapticSettings()->setPhysicsSEATransitionValueHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSEAScaleXHigh: ctor 41F48F, exec 41F54D -> +0x490, conv 41F500
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEAScaleXHigh, hapticSettings()->setPhysicsSEAScaleXHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSEAScaleYHigh: ctor 41F574, exec 41F632 -> +0x498, conv 41F5E5
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEAScaleYHigh, hapticSettings()->setPhysicsSEAScaleYHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSEAScaleZHigh: ctor 41F659, exec 41F717 -> +0x4A0, conv 41F6CA
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEAScaleZHigh, hapticSettings()->setPhysicsSEAScaleZHigh, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setPhysicsSEASmoothTimeXLow: ctor 41F73E, exec 41F7FC -> +0x4D8, conv 41F7AF
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEASmoothTimeXLow, hapticSettings()->setPhysicsSEASmoothTimeXLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSEASmoothTimeYLow: ctor 41F820, exec 41F8DE -> +0x4E0, conv 41F891
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEASmoothTimeYLow, hapticSettings()->setPhysicsSEASmoothTimeYLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSEASmoothTimeZLow: ctor 41F902, exec 41F9C0 -> +0x4E8, conv 41F973
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEASmoothTimeZLow, hapticSettings()->setPhysicsSEASmoothTimeZLow, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSEASmoothTimeXMed: ctor 41F9E4, exec 41FAA2 -> +0x4F0, conv 41FA55
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEASmoothTimeXMed, hapticSettings()->setPhysicsSEASmoothTimeXMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSEASmoothTimeYMed: ctor 41FAC6, exec 41FB84 -> +0x4F8, conv 41FB37
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEASmoothTimeYMed, hapticSettings()->setPhysicsSEASmoothTimeYMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSEASmoothTimeZMed: ctor 41FBA8, exec 41FC66 -> +0x500, conv 41FC19
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEASmoothTimeZMed, hapticSettings()->setPhysicsSEASmoothTimeZMed, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSEASmoothTimeXHigh: ctor 41FC8A, exec 41FD48 -> +0x508, conv 41FCFB
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEASmoothTimeXHigh, hapticSettings()->setPhysicsSEASmoothTimeXHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSEASmoothTimeYHigh: ctor 41FD6C, exec 41FE2A -> +0x510, conv 41FDDD
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEASmoothTimeYHigh, hapticSettings()->setPhysicsSEASmoothTimeYHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setPhysicsSEASmoothTimeZHigh: ctor 41FE4E, exec 41FF0C -> +0x518, conv 41FEBF
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPhysicsSEASmoothTimeZHigh, hapticSettings()->setPhysicsSEASmoothTimeZHigh, ::dice::hfe::g_hapticSettings != 0, int, kSettingsConsoleTag)
// setDamageScale: ctor 41FF30, exec 41FFEE -> +0x520, conv 41FFA1
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setDamageScale, hapticSettings()->setDamageScale, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScalePISTOL: ctor 420015, exec 4200D3 -> +0x5E8, conv 420086
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScalePISTOL, hapticSettings()->setRecoilPunchScalePISTOL, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimePISTOL: ctor 4200FA, exec 4201B8 -> +0x5F0, conv 42016B
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimePISTOL, hapticSettings()->setRecoilPunchTimePISTOL, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScalePISTOL: ctor 4201DF, exec 42029D -> +0x5F8, conv 420250
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScalePISTOL, hapticSettings()->setRecoilYawScalePISTOL, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScalePISTOL: ctor 4202C4, exec 420382 -> +0x600, conv 420335
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScalePISTOL, hapticSettings()->setRecoilPitchScalePISTOL, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleRIFLE: ctor 4203A9, exec 420467 -> +0x548, conv 42041A
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleRIFLE, hapticSettings()->setRecoilPunchScaleRIFLE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeRIFLE: ctor 42048E, exec 42054C -> +0x550, conv 4204FF
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeRIFLE, hapticSettings()->setRecoilPunchTimeRIFLE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleRIFLE: ctor 420573, exec 420631 -> +0x558, conv 4205E4
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleRIFLE, hapticSettings()->setRecoilYawScaleRIFLE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleRIFLE: ctor 420658, exec 420716 -> +0x560, conv 4206C9
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleRIFLE, hapticSettings()->setRecoilPitchScaleRIFLE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleCARBINE: ctor 42073D, exec 4207FB -> +0x588, conv 4207AE
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleCARBINE, hapticSettings()->setRecoilPunchScaleCARBINE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeCARBINE: ctor 420822, exec 4208E0 -> +0x590, conv 420893
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeCARBINE, hapticSettings()->setRecoilPunchTimeCARBINE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleCARBINE: ctor 420907, exec 4209C5 -> +0x598, conv 420978
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleCARBINE, hapticSettings()->setRecoilYawScaleCARBINE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleCARBINE: ctor 4209EC, exec 420AAA -> +0x5A0, conv 420A5D
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleCARBINE, hapticSettings()->setRecoilPitchScaleCARBINE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleSHOTGUN: ctor 420AD1, exec 420B8F -> +0x648, conv 420B42
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleSHOTGUN, hapticSettings()->setRecoilPunchScaleSHOTGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeSHOTGUN: ctor 420BB6, exec 420C74 -> +0x650, conv 420C27
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeSHOTGUN, hapticSettings()->setRecoilPunchTimeSHOTGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleSHOTGUN: ctor 420C9B, exec 420D59 -> +0x658, conv 420D0C
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleSHOTGUN, hapticSettings()->setRecoilYawScaleSHOTGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleSHOTGUN: ctor 420D80, exec 420E3E -> +0x660, conv 420DF1
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleSHOTGUN, hapticSettings()->setRecoilPitchScaleSHOTGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleSNIPER: ctor 420E65, exec 420F23 -> +0x5C8, conv 420ED6
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleSNIPER, hapticSettings()->setRecoilPunchScaleSNIPER, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeSNIPER: ctor 420F4A, exec 421008 -> +0x5D0, conv 420FBB
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeSNIPER, hapticSettings()->setRecoilPunchTimeSNIPER, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleSNIPER: ctor 42102F, exec 4210ED -> +0x5D8, conv 4210A0
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleSNIPER, hapticSettings()->setRecoilYawScaleSNIPER, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleSNIPER: ctor 421114, exec 4211D2 -> +0x5E0, conv 421185
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleSNIPER, hapticSettings()->setRecoilPitchScaleSNIPER, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleRIFLELAUNCHER: ctor 4211F9, exec 4212B7 -> +0x568, conv 42126A
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleRIFLELAUNCHER, hapticSettings()->setRecoilPunchScaleRIFLELAUNCHER, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeRIFLELAUNCHER: ctor 4212DE, exec 42139C -> +0x570, conv 42134F
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeRIFLELAUNCHER, hapticSettings()->setRecoilPunchTimeRIFLELAUNCHER, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleRIFLELAUNCHER: ctor 4213C3, exec 421481 -> +0x578, conv 421434
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleRIFLELAUNCHER, hapticSettings()->setRecoilYawScaleRIFLELAUNCHER, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleRIFLELAUNCHER: ctor 4214A8, exec 421566 -> +0x580, conv 421519
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleRIFLELAUNCHER, hapticSettings()->setRecoilPitchScaleRIFLELAUNCHER, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleLAUNCHER: ctor 42158D, exec 42164B -> +0x608, conv 4215FE
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleLAUNCHER, hapticSettings()->setRecoilPunchScaleLAUNCHER, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeLAUNCHER: ctor 421672, exec 421730 -> +0x610, conv 4216E3
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeLAUNCHER, hapticSettings()->setRecoilPunchTimeLAUNCHER, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleLAUNCHER: ctor 421757, exec 421815 -> +0x618, conv 4217C8
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleLAUNCHER, hapticSettings()->setRecoilYawScaleLAUNCHER, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleLAUNCHER: ctor 42183C, exec 4218FA -> +0x620, conv 4218AD
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleLAUNCHER, hapticSettings()->setRecoilPitchScaleLAUNCHER, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleLMG: ctor 421921, exec 4219DF -> +0x5A8, conv 421992
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleLMG, hapticSettings()->setRecoilPunchScaleLMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeLMG: ctor 421A06, exec 421AC4 -> +0x5B0, conv 421A77
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeLMG, hapticSettings()->setRecoilPunchTimeLMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleLMG: ctor 421AEB, exec 421BA9 -> +0x5B8, conv 421B5C
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleLMG, hapticSettings()->setRecoilYawScaleLMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleLMG: ctor 421BD0, exec 421C8E -> +0x5C0, conv 421C41
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleLMG, hapticSettings()->setRecoilPitchScaleLMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleSMG: ctor 421CB5, exec 421D73 -> +0x628, conv 421D26
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleSMG, hapticSettings()->setRecoilPunchScaleSMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeSMG: ctor 421D9A, exec 421E58 -> +0x630, conv 421E0B
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeSMG, hapticSettings()->setRecoilPunchTimeSMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleSMG: ctor 421E7F, exec 421F3D -> +0x638, conv 421EF0
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleSMG, hapticSettings()->setRecoilYawScaleSMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleSMG: ctor 421F64, exec 422022 -> +0x640, conv 421FD5
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleSMG, hapticSettings()->setRecoilPitchScaleSMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleKNIFE: ctor 422049, exec 422107 -> +0x668, conv 4220BA
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleKNIFE, hapticSettings()->setRecoilPunchScaleKNIFE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeKNIFE: ctor 42212E, exec 4221EC -> +0x670, conv 42219F
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeKNIFE, hapticSettings()->setRecoilPunchTimeKNIFE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleKNIFE: ctor 422213, exec 4222D1 -> +0x678, conv 422284
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleKNIFE, hapticSettings()->setRecoilYawScaleKNIFE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleKNIFE: ctor 4222F8, exec 4223B6 -> +0x680, conv 422369
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleKNIFE, hapticSettings()->setRecoilPitchScaleKNIFE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleDEFIB: ctor 4223DD, exec 42249B -> +0x688, conv 42244E
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleDEFIB, hapticSettings()->setRecoilPunchScaleDEFIB, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeDEFIB: ctor 4224C2, exec 422580 -> +0x690, conv 422533
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeDEFIB, hapticSettings()->setRecoilPunchTimeDEFIB, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleDEFIB: ctor 4225A7, exec 422665 -> +0x698, conv 422618
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleDEFIB, hapticSettings()->setRecoilYawScaleDEFIB, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleDEFIB: ctor 42268C, exec 42274A -> +0x6A0, conv 4226FD
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleDEFIB, hapticSettings()->setRecoilPitchScaleDEFIB, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleDROP: ctor 422771, exec 42282F -> +0x6A8, conv 4227E2
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleDROP, hapticSettings()->setRecoilPunchScaleDROP, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeDROP: ctor 422856, exec 422914 -> +0x6B0, conv 4228C7
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeDROP, hapticSettings()->setRecoilPunchTimeDROP, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleDROP: ctor 42293B, exec 4229F9 -> +0x6B8, conv 4229AC
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleDROP, hapticSettings()->setRecoilYawScaleDROP, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleDROP: ctor 422A20, exec 422ADE -> +0x6C0, conv 422A91
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleDROP, hapticSettings()->setRecoilPitchScaleDROP, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleTHROWN: ctor 422B05, exec 422BC3 -> +0x6C8, conv 422B76
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleTHROWN, hapticSettings()->setRecoilPunchScaleTHROWN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeTHROWN: ctor 422BEA, exec 422CA8 -> +0x6D0, conv 422C5B
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeTHROWN, hapticSettings()->setRecoilPunchTimeTHROWN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleTHROWN: ctor 422CCF, exec 422D8D -> +0x6D8, conv 422D40
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleTHROWN, hapticSettings()->setRecoilYawScaleTHROWN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleTHROWN: ctor 422DB4, exec 422E72 -> +0x6E0, conv 422E25
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleTHROWN, hapticSettings()->setRecoilPitchScaleTHROWN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleV_LMG: ctor 422E99, exec 422F57 -> +0x6E8, conv 422F0A
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleV_LMG, hapticSettings()->setRecoilPunchScaleV_LMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeV_LMG: ctor 422F7E, exec 42303C -> +0x6F0, conv 422FEF
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeV_LMG, hapticSettings()->setRecoilPunchTimeV_LMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleV_LMG: ctor 423063, exec 423121 -> +0x6F8, conv 4230D4
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleV_LMG, hapticSettings()->setRecoilYawScaleV_LMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleV_LMG: ctor 423148, exec 423206 -> +0x700, conv 4231B9
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleV_LMG, hapticSettings()->setRecoilPitchScaleV_LMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleV_HMG: ctor 42322D, exec 4232EB -> +0x708, conv 42329E
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleV_HMG, hapticSettings()->setRecoilPunchScaleV_HMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeV_HMG: ctor 423312, exec 4233D0 -> +0x710, conv 423383
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeV_HMG, hapticSettings()->setRecoilPunchTimeV_HMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleV_HMG: ctor 4233F7, exec 4234B5 -> +0x718, conv 423468
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleV_HMG, hapticSettings()->setRecoilYawScaleV_HMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleV_HMG: ctor 4234DC, exec 42359A -> +0x720, conv 42354D
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleV_HMG, hapticSettings()->setRecoilPitchScaleV_HMG, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleV_HELIGUN: ctor 4235C1, exec 42367F -> +0x728, conv 423632
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleV_HELIGUN, hapticSettings()->setRecoilPunchScaleV_HELIGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeV_HELIGUN: ctor 4236A6, exec 423764 -> +0x730, conv 423717
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeV_HELIGUN, hapticSettings()->setRecoilPunchTimeV_HELIGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleV_HELIGUN: ctor 42378B, exec 423849 -> +0x738, conv 4237FC
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleV_HELIGUN, hapticSettings()->setRecoilYawScaleV_HELIGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleV_HELIGUN: ctor 423870, exec 42392E -> +0x740, conv 4238E1
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleV_HELIGUN, hapticSettings()->setRecoilPitchScaleV_HELIGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleV_AIRGUN: ctor 423955, exec 423A13 -> +0x748, conv 4239C6
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleV_AIRGUN, hapticSettings()->setRecoilPunchScaleV_AIRGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeV_AIRGUN: ctor 423A3A, exec 423AF8 -> +0x750, conv 423AAB
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeV_AIRGUN, hapticSettings()->setRecoilPunchTimeV_AIRGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleV_AIRGUN: ctor 423B1F, exec 423BDD -> +0x758, conv 423B90
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleV_AIRGUN, hapticSettings()->setRecoilYawScaleV_AIRGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleV_AIRGUN: ctor 423C04, exec 423CC2 -> +0x760, conv 423C75
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleV_AIRGUN, hapticSettings()->setRecoilPitchScaleV_AIRGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleV_MISSILE: ctor 423CE9, exec 423DA7 -> +0x768, conv 423D5A
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleV_MISSILE, hapticSettings()->setRecoilPunchScaleV_MISSILE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeV_MISSILE: ctor 423DCE, exec 423E8C -> +0x770, conv 423E3F
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeV_MISSILE, hapticSettings()->setRecoilPunchTimeV_MISSILE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleV_MISSILE: ctor 423EB3, exec 423F71 -> +0x778, conv 423F24
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleV_MISSILE, hapticSettings()->setRecoilYawScaleV_MISSILE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleV_MISSILE: ctor 423F98, exec 424056 -> +0x780, conv 424009
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleV_MISSILE, hapticSettings()->setRecoilPitchScaleV_MISSILE, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleV_ARMORCANNON: ctor 42407D, exec 42413B -> +0x788, conv 4240EE
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleV_ARMORCANNON, hapticSettings()->setRecoilPunchScaleV_ARMORCANNON, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeV_ARMORCANNON: ctor 424162, exec 424220 -> +0x790, conv 4241D3
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeV_ARMORCANNON, hapticSettings()->setRecoilPunchTimeV_ARMORCANNON, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleV_ARMORCANNON: ctor 424247, exec 424305 -> +0x798, conv 4242B8
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleV_ARMORCANNON, hapticSettings()->setRecoilYawScaleV_ARMORCANNON, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleV_ARMORCANNON: ctor 42432C, exec 4243EA -> +0x7A0, conv 42439D
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleV_ARMORCANNON, hapticSettings()->setRecoilPitchScaleV_ARMORCANNON, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchScaleV_COAXIALGUN: ctor 424411, exec 4244CF -> +0x7A8, conv 424482
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchScaleV_COAXIALGUN, hapticSettings()->setRecoilPunchScaleV_COAXIALGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPunchTimeV_COAXIALGUN: ctor 4244F6, exec 4245B4 -> +0x7B0, conv 424567
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPunchTimeV_COAXIALGUN, hapticSettings()->setRecoilPunchTimeV_COAXIALGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilYawScaleV_COAXIALGUN: ctor 4245FB, exec 4246B9 -> +0x7B8, conv 42466C
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilYawScaleV_COAXIALGUN, hapticSettings()->setRecoilYawScaleV_COAXIALGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setRecoilPitchScaleV_COAXIALGUN: ctor 4246E0, exec 42479E -> +0x7C0, conv 424751
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRecoilPitchScaleV_COAXIALGUN, hapticSettings()->setRecoilPitchScaleV_COAXIALGUN, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setGeneralShakeScale: ctor 4247C5, exec 424883 -> +0x7D8, conv 424836
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setGeneralShakeScale, hapticSettings()->setGeneralShakeScale, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setExplosionShakeScale: ctor 4248AA, exec 424968 -> +0x7E0, conv 42491B
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setExplosionShakeScale, hapticSettings()->setExplosionShakeScale, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// setSpeedShakeScale: ctor 42498F, exec 424A4D -> +0x7E8, conv 424A00
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setSpeedShakeScale, hapticSettings()->setSpeedShakeScale, ::dice::hfe::g_hapticSettings != 0, float, kSettingsConsoleTag)
// addWeaponClassMap: ctor 424A74, exec 424B05 -> +0x7F0, conv 424B4D
BF2_CONSOLE_METHOD_2_VALUE_ACTIVE(addWeaponClassMap, hapticSettings()->addWeaponClassMap, ::dice::hfe::g_hapticSettings != 0, std::string, int, kSettingsConsoleTag)
BF2_CONSOLE_OBJECT("GlobalSettings", 1, 0)
// BF2.exe 0x424C6B/0x424DAC capture the string before the void flag and by-value call.
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setDefaultUser, consoleGlobalSetDefaultUser,
                            g_globalSettings != 0, std::string, kLocalProfileConsoleTag)
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setNamePrefix, consoleGlobalSetNamePrefix,
                            g_globalSettings != 0, std::string, kLocalProfileConsoleTag)
BF2_CONSOLE_OBJECT("MenuTeamManager", 2, 0)
// Static initialization order8432B7,8432CD,8432E3,8432F9. Do not add a lowercase
// addweapon alias: the one retail spelling already resolves case-insensitively.
namespace { namespace menu_team_console {
AddTeamBinding addTeamBinding;
} }
namespace { namespace menu_team_console {
SetTeamIdBinding setTeamIdBinding;
} }
namespace { namespace menu_team_console {
AddKitBinding addKitBinding;
} }
namespace { namespace menu_team_console {
AddWeaponBinding addWeaponBinding;
} }
BF2_CONSOLE_OBJECT("GameServerSettings", 2, 0)
// setServerName: ctor 425472, exec 4254EF -> +0x24, conv 42553E
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setServerName, gameServerSettings()->setServerName, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setPassword: ctor 4255B3, exec 425624 -> +0x2C, conv 425673
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setPassword, gameServerSettings()->setPassword, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setInternet: ctor 4256E8, exec 4257A6 -> +0x34, conv 425759
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setInternet, gameServerSettings()->setInternet, ::dice::hfe::g_gameServerSettings != 0, bool, kSettingsConsoleTag)
// setMaxPlayers: ctor 4257D1, exec 42588F -> +0x44, conv 425842
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setMaxPlayers, gameServerSettings()->setMaxPlayers, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setGameMode: ctor 4258B0, exec 425921 -> +0x4C, conv 425970
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setGameMode, gameServerSettings()->setGameMode, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setStartDelay: ctor 4259E5, exec 425AA3 -> +0x54, conv 425A56
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setStartDelay, gameServerSettings()->setStartDelay, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setEndDelay: ctor 425AC4, exec 425B82 -> +0x5C, conv 425B35
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setEndDelay, gameServerSettings()->setEndDelay, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setSpawnTime: ctor 425BA3, exec 425C61 -> +0x64, conv 425C14
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setSpawnTime, gameServerSettings()->setSpawnTime, ::dice::hfe::g_gameServerSettings != 0, float, kSettingsConsoleTag)
// setManDownTime: ctor 425C85, exec 425D43 -> +0x6C, conv 425CF6
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setManDownTime, gameServerSettings()->setManDownTime, ::dice::hfe::g_gameServerSettings != 0, float, kSettingsConsoleTag)
// setTicketRatio: ctor 425D67, exec 425E25 -> +0x74, conv 425DD8
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setTicketRatio, gameServerSettings()->setTicketRatio, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setRoundsPerMap: ctor 425E46, exec 425F04 -> +0x7C, conv 425EB7
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setRoundsPerMap, gameServerSettings()->setRoundsPerMap, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setTimeLimit: ctor 425F25, exec 425FE3 -> +0x84, conv 425F96
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setTimeLimit, gameServerSettings()->setTimeLimit, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setScoreLimit: ctor 426007, exec 4260C5 -> +0x8C, conv 426078
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setScoreLimit, gameServerSettings()->setScoreLimit, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setSoldierFF: ctor 4260E9, exec 4261A7 -> +0x94, conv 42615A
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setSoldierFF, gameServerSettings()->setSoldierFF, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setVehicleFF: ctor 4261CB, exec 426289 -> +0x9C, conv 42623C
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setVehicleFF, gameServerSettings()->setVehicleFF, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setSoldierSplashFF: ctor 4262AD, exec 42636B -> +0xA4, conv 42631E
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setSoldierSplashFF, gameServerSettings()->setSoldierSplashFF, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setVehicleSplashFF: ctor 42638F, exec 42644D -> +0xAC, conv 426400
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setVehicleSplashFF, gameServerSettings()->setVehicleSplashFF, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setPunishTeamKills: ctor 426471, exec 42652F -> +0xB4, conv 4264E2
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setPunishTeamKills, gameServerSettings()->setPunishTeamKills, ::dice::hfe::g_gameServerSettings != 0, bool, kSettingsConsoleTag)
// setVoteTime: ctor 42655D, exec 42661B -> +0xBC, conv 4265CE
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setVoteTime, gameServerSettings()->setVoteTime, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setMinPlayersForVoting: ctor 42663F, exec 4266FD -> +0xC4, conv 4266B0
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setMinPlayersForVoting, gameServerSettings()->setMinPlayersForVoting, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setTeamVoteOnly: ctor 426721, exec 4267DF -> +0xCC, conv 426792
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setTeamVoteOnly, gameServerSettings()->setTeamVoteOnly, ::dice::hfe::g_gameServerSettings != 0, bool, kSettingsConsoleTag)
// setVoipEnabled: ctor 42680D, exec 4268CB -> +0xD4, conv 42687E
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setVoipEnabled, gameServerSettings()->setVoipEnabled, ::dice::hfe::g_gameServerSettings != 0, bool, kSettingsConsoleTag)
// setVoipQuality: ctor 4268F9, exec 4269B7 -> +0xDC, conv 42696A
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setVoipQuality, gameServerSettings()->setVoipQuality, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setVoipServerRemote: ctor 4269DB, exec 426A99 -> +0xE4, conv 426A4C
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setVoipServerRemote, gameServerSettings()->setVoipServerRemote, ::dice::hfe::g_gameServerSettings != 0, bool, kSettingsConsoleTag)
// setVoipServerRemoteIP: ctor 426AC7, exec 426B38 -> +0xEC, conv 426B8A
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setVoipServerRemoteIP, gameServerSettings()->setVoipServerRemoteIP, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setVoipServerPort: ctor 426BFF, exec 426CBD -> +0xF4, conv 426C70
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setVoipServerPort, gameServerSettings()->setVoipServerPort, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setVoipBFClientPort: ctor 426CE1, exec 426D9F -> +0xFC, conv 426D52
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setVoipBFClientPort, gameServerSettings()->setVoipBFClientPort, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setVoipBFServerPort: ctor 426DC3, exec 426E81 -> +0x104, conv 426E34
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setVoipBFServerPort, gameServerSettings()->setVoipBFServerPort, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setVoipSharedPassword: ctor 426EA5, exec 426F16 -> +0x10C, conv 426F68
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setVoipSharedPassword, gameServerSettings()->setVoipSharedPassword, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setGameSpyPort: ctor 426FDD, exec 42709B -> +0x114, conv 42704E
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setGameSpyPort, gameServerSettings()->setGameSpyPort, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setAllowNATNegotation: ctor 4270BF, exec 42717D -> +0x11C, conv 427130; tree method setAllowNATNegotiation
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAllowNATNegotation, gameServerSettings()->setAllowNATNegotiation, ::dice::hfe::g_gameServerSettings != 0, bool, kSettingsConsoleTag)
// setInterfaceIP: ctor 4271AB, exec 42721C -> +0x124, conv 42726E
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setInterfaceIP, gameServerSettings()->setInterfaceIP, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setAutoRecord: ctor 4272E3, exec 4273A1 -> +0x12C, conv 427354
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAutoRecord, gameServerSettings()->setAutoRecord, ::dice::hfe::g_gameServerSettings != 0, bool, kSettingsConsoleTag)
// setTimeBeforeRestartMap: ctor 4273CF, exec 42748D -> +0x154, conv 427440
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setTimeBeforeRestartMap, gameServerSettings()->setTimeBeforeRestartMap, ::dice::hfe::g_gameServerSettings != 0, float, kSettingsConsoleTag)
// setDemoIndexURL: ctor 4274B4, exec 427525 -> +0x134, conv 427577
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setDemoIndexURL, gameServerSettings()->setDemoIndexURL, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setDemoDownloadURL: ctor 4275EC, exec 42765D -> +0x13C, conv 4276AF
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setDemoDownloadURL, gameServerSettings()->setDemoDownloadURL, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setDemoHook: ctor 427724, exec 427795 -> +0x144, conv 4277E7
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setDemoHook, gameServerSettings()->setDemoHook, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setAdminScript: ctor 42785C, exec 4278CD -> +0x14C, conv 42791F
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setAdminScript, gameServerSettings()->setAdminScript, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setSponsorText: ctor 427994, exec 427A05 -> +0x15C, conv 427A57
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setSponsorText, gameServerSettings()->setSponsorText, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setSponsorLogoURL: ctor 427ACC, exec 427B3D -> +0x164, conv 427B8F
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setSponsorLogoURL, gameServerSettings()->setSponsorLogoURL, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setCommunityLogoURL: ctor 427C04, exec 427C75 -> +0x18C, conv 427CC7; tree method setField1D8
BF2_CONSOLE_METHOD_1_VALUE_ACTIVE(setCommunityLogoURL, gameServerSettings()->setField1D8, ::dice::hfe::g_gameServerSettings != 0, std::string, kSettingsConsoleTag)
// setSvPunkBuster: ctor 427D3C, exec 427DFA -> +0x184, conv 427DAD
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setSvPunkBuster, gameServerSettings()->setSvPunkBuster, ::dice::hfe::g_gameServerSettings != 0, bool, kSettingsConsoleTag)
// setAutoBalanceTeam: ctor 427E28, exec 427EE6 -> +0x16C, conv 427E99
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAutoBalanceTeam, gameServerSettings()->setAutoBalanceTeam, ::dice::hfe::g_gameServerSettings != 0, bool, kSettingsConsoleTag)
// setAutoRecordRounds: ctor 427F14, exec 427FD2 -> +0x174, conv 427F85
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setAutoRecordRounds, gameServerSettings()->setAutoRecordRounds, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setTeamRatio: ctor 427FF6, exec 4280B4 -> +0x17C, conv 428067
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setTeamRatio, gameServerSettings()->setTeamRatio, ::dice::hfe::g_gameServerSettings != 0, float, kSettingsConsoleTag)
// setFriendlyFireWithMines: ctor 4280DB, exec 428199 -> +0x194, conv 42814C
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setFriendlyFireWithMines, gameServerSettings()->setFriendlyFireWithMines, ::dice::hfe::g_gameServerSettings != 0, bool, kSettingsConsoleTag)
// setCoopBotRatio: ctor 4281C7, exec 428285 -> +0x19C, conv 428238
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setCoopBotRatio, gameServerSettings()->setCoopBotRatio, ::dice::hfe::g_gameServerSettings != 0, float, kSettingsConsoleTag)
// setCoopBotCount: ctor 4282AC, exec 42836A -> +0x1A4, conv 42831D
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setCoopBotCount, gameServerSettings()->setCoopBotCount, ::dice::hfe::g_gameServerSettings != 0, int, kSettingsConsoleTag)
// setCoopBotDifficulty: ctor 42838E, exec 42844C -> +0x1AC, conv 4283FF
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setCoopBotDifficulty, gameServerSettings()->setCoopBotDifficulty, ::dice::hfe::g_gameServerSettings != 0, float, kSettingsConsoleTag)
// setNoVehicles: ctor 428473, exec 428531 -> +0x1B4, conv 4284E4
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(setNoVehicles, gameServerSetNoVehicles, ::dice::hfe::g_gameServerSettings != 0, float, kSettingsConsoleTag)
} }
#endif

// openbf2.hud.chatWidth - [CHOSEN, not recovered] chat and kill line length on the widescreen
// canvas, in HUD units: 0 (default) by screen shape, above 0 that width, below 0 retail wrapping.
// It applies to lines written after the change. Access 1, so the typed console can set it.
#if !DEDICATED
namespace dice { namespace hfe {
BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.chatWidth", int, true, hud::hudChatWidthSetting(),
                              hud::setHudChatWidthSetting, kBF2RenderConsoleTag)

// [CHOSEN, not recovered] Free aim from the hip: the client's on/off switch, under the first name.
// The values per weapon are the FreeAimComp lines in its tweak. Access level 1: the typed console
// only reaches access-1 objects.
BF2_CONSOLE_OBJECT("renderer", 1, 0)
BF2_CONSOLE_PROPERTY_FN(freeAim, int, true, ::dice::hfe::freeaim::getEnabled(),
                        ::dice::hfe::freeaim::setEnabled, kBF2RenderConsoleTag)

// [CHOSEN, not recovered] The openbf2.* name of the switch, for settings/openbf2-clientsettings.con
// and the console. The console splits at the first dot, so the object is "openbf2" and the rest
// belongs to the function name.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAim", int, true, ::dice::hfe::freeaim::getEnabled(),
                              ::dice::hfe::freeaim::setEnabled, kBF2RenderConsoleTag)
// The free aim live values (BF2FreeAim.h, Tuning): feature switches, console replacements for the
// weapon values (below 0 keeps the weapon's), and free aim while zoomed.
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAds", int, true, freeAimGetAds(),
                              freeAimSetAds, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsYaw", float, true, freeAimGetAdsYaw(),
                              freeAimSetAdsYaw, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsPitch", float, true, freeAimGetAdsPitch(),
                              freeAimSetAdsPitch, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsShare", float, true, freeAimGetAdsShare(),
                              freeAimSetAdsShare, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsMinFov", float, true, freeAimGetAdsMinFov(),
                              freeAimSetAdsMinFov, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsZoomTime", float, true, freeAimGetAdsZoomTime(),
                              freeAimSetAdsZoomTime, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimSwayOnWeapon", float, true, freeAimGetSwayOnWeapon(),
                              freeAimSetSwayOnWeapon, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimRecoilOnWeapon", float, true, freeAimGetRecoilOnWeapon(),
                              freeAimSetRecoilOnWeapon, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsSwayOnWeapon", float, true, freeAimGetAdsSwayOnWeapon(),
                              freeAimSetAdsSwayOnWeapon, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsRecoilOnWeapon", float, true, freeAimGetAdsRecoilOnWeapon(),
                              freeAimSetAdsRecoilOnWeapon, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimRecoilCounter", float, true, freeAimGetRecoilCounter(),
                              freeAimSetRecoilCounter, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimAdsRecoilLimit", float, true, freeAimGetAdsRecoilLimit(),
                              freeAimSetAdsRecoilLimit, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("weapon.preset", std::string, true, weaponPresetGet(),
                              weaponPresetSet, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimBipod", int, true, freeAimGetBipod(),
                              freeAimSetBipod, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimYawLimit", float, true, freeAimGetYawLimit(),
                              freeAimSetYawLimit, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimPitchLimit", float, true, freeAimGetPitchLimit(),
                              freeAimSetPitchLimit, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimCameraShare", float, true, freeAimGetCameraShare(),
                              freeAimSetCameraShare, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimShape", int, true, freeAimGetShape(),
                              freeAimSetShape, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimZoomTime", float, true, freeAimGetZoomTime(),
                              freeAimSetZoomTime, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimSprintTime", float, true, freeAimGetSprintTime(),
                              freeAimSetSprintTime, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("renderer.freeAimSprintCenter", int, true, freeAimGetSprintCenter(),
                              freeAimSetSprintCenter, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.freeAimRose", int, true, freeAimGetRose(),
                              freeAimSetRose, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.freeAimHitIndicator", int, true, freeAimGetHitIndicator(),
                              freeAimSetHitIndicator, kBF2RenderConsoleTag)
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.freeAimHideSights", int, true, freeAimGetHideSights(),
                              freeAimSetHideSights, kBF2RenderConsoleTag)
// openbf2.hud.freeAimCrosshair -1/0/1 (default -1, the weapon's): the hip crosshair follows the free aim weapon.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.freeAimCrosshair", int, true, ::dice::hfe::freeaim::getCrosshair(),
                              ::dice::hfe::freeaim::setCrosshair, kBF2RenderConsoleTag)
} }
#endif

// Static declarations retain the original list order in every image.
namespace dice { namespace hfe {
BF2_CONSOLE_OBJECT("squadManager", 2, 0)
// ELF ConsoleClass590..593 executors 0x087B5310 / 0x087B5690 / 0x087B5850 /
// 0x087B5BC0; BF2.exe 0x42862C / 0x42870E / 0x428784 / 0x428860.
// Static, void commands; the shared gate tests only the global game pointer.
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(joinSquad, ::dice::hfe::game->joinSquad,
                                   ::dice::hfe::game != 0, int, kModuleGameConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(leaveSquad, ::dice::hfe::game->leaveSquad,
                                   ::dice::hfe::game != 0, int, kModuleGameConsoleTag)
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(makeMeCommander, ::dice::hfe::game->makeMeCommander,
                                   ::dice::hfe::game != 0, kModuleGameConsoleTag)
BF2_CONSOLE_METHOD_1_STATIC_ACTIVE(popNextCommanderApplicant, ::dice::hfe::game->popNextCommanderApplicant,
                                   ::dice::hfe::game != 0, int, kModuleGameConsoleTag)
BF2_CONSOLE_METHOD_2_STATIC_ACTIVE(changeSquadName, squadChangeSquadName,
                                   ::dice::hfe::game != 0, std::string, bool, kModuleGameConsoleTag)
BF2_CONSOLE_METHOD_2_RET_ACTIVE(listSquadMembers, ::dice::hfe::game->listSquadMembers,
                                std::string, ::dice::hfe::game != 0, int, int, kModuleGameConsoleTag)
BF2_CONSOLE_METHOD_1_RET_ACTIVE(listSquads, ::dice::hfe::game->listSquads,
                                std::string, ::dice::hfe::game != 0, int, kModuleGameConsoleTag)
BF2_CONSOLE_OBJECT("renderer", 2, 0)
// ELF 0x087B7040 / 0x087B73B0: both active predicates return false.
#if DEDICATED
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(listScreenModes, rendererListScreenModes,
                                   false, kBF2RenderConsoleTag)
#endif
#if DEDICATED
#else
BF2_CONSOLE_METHOD_0_STATIC_ACTIVE(listScreenModes, rendererListScreenModes,
                                   ::dice::hfe::g_bf2Render != 0, kBF2RenderConsoleTag)
#endif
#if DEDICATED
BF2_CONSOLE_PROPERTY_FN(screenMode, int, false, rendererScreenMode(), rendererSetScreenMode,
                        kBF2RenderConsoleTag)
#endif
// Gets or selects the renderer's display-mode index. An out-of-range write is fatal;
// 1 is the initial unselected value, not a valid mode to set.
#if DEDICATED
#else
BF2_CONSOLE_PROPERTY(screenMode, int, ::dice::hfe::g_bf2Render, setDisplayMode, getDisplayModeIndex,
                     kBF2RenderConsoleTag)
#endif
BF2_CONSOLE_OBJECT("pythonHost", 2, 0)
// ELF ConsoleClass624 executor 0x087B7A20; BF2.exe 0x428E79.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(reinitialize, python::pythonHost()->reinitialize, bool,
                                python::pythonHost() != 0, kModuleGameConsoleTag)
namespace { PythonSendCommandConsole s_pythonSendCommandConsole; }
BF2_CONSOLE_OBJECT("sv", 1, 0)
// > ctor 0x4CE930 / executor 0x4CE9C0. Method, not a property: argc 0 only, bool reply.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(load, svLoad, bool, svReceiver() != 0, kSvConsoleTag)
// Saves server settings and returns whether the write succeeded.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(save, svSave, bool, svReceiver() != 0, kSvConsoleTag)
// > ctor 0x4CEB10 / executor 0x4CEC00. Raw std::string both ways, no side effect: this
// only names the file a later sv.load would run, it does not run it.
BF2_SV_FIELD(configFile, std::string, m_configFile)
// serverName: 0x82AC80 -> ctor 0x4CED40; ELF registration 0x87B202F, executor 0x87BCA40.
BF2_SV_FIELD(serverName, std::string, m_serverName)
// password: 0x82AC84 -> ctor 0x4CEF80 / executor 0x4CF0F0. Status-string family. GET streams the
// RAW field through the executor's own ostringstream (helper PE 0x4CF1F0) - it does NOT call
// getPassword(), so the console shows a ranked server's configured password even though every
// other consumer, including io::NetServer, receives the empty string.
BF2_CONSOLE_GETSET_1(password, std::string, svReceiver() != 0, svReceiver()->m_password,
                     svPasswordSet, kSvConsoleTag)
// internet: 0x82AC88 -> ctor 0x4CF240 / executor 0x4CF390. Type 0, argc 0..1;
// SET returns setInternet's status string, GET reads the raw field.
BF2_CONSOLE_GETSET_1(internet, bool, svReceiver() != 0, svReceiver()->m_internet, svInternetSet, kSvConsoleTag)
namespace { static ConsoleClassMaxConnectionType s_consoleMaxConnectionType; }
// welcomeMessage: 0x82AC90 -> ctor 0x4CF6F0 / executor 0x4CF7E0. SET calls setWelcomeMessage, which
// publishes into ServerInfo's welcome list (truncating to 256 chars) before storing the untruncated
// text here - so GET can return a longer string than the browser ever sees.
BF2_SV_SETTER(welcomeMessage, std::string, m_welcomeMessage, setWelcomeMessage)
// serverIP: ConsoleClass656. ELF registration 0x87B1A1C / executor 0x87BEDE0;
// PE slot 0x82AC94 -> ctor 0x4CF920 / executor 0x4CFA10. String field +0x1C ELF / +0x7C PE.
// Empty still means INADDR_ANY. No address validation or live-listener rebind is performed.
BF2_SV_FIELD(serverIP, std::string, m_serverIP)
// serverPort: ConsoleClass657, 0x82AC98 -> ctor 0x4CFB60 / executor 0x4CFCB0. Status-string family.
// It configures the stored port only: GameServer reads m_serverPort
// when it builds the listener, so a SET after startServer is refused by the setter's own
// running-server gate rather than rebinding anything, and CLI `+port` still wins where it is used.
BF2_CONSOLE_GETSET_1(serverPort, int, svReceiver() != 0, svReceiver()->m_serverPort,
                     svServerPortSet, kSvConsoleTag)
// SET updates ServerInfo and marks it dirty; GET reads the stored setting directly.
BF2_SV_SETTER(allowFreeCam, bool, m_allowFreeCam, setAllowFreeCam)
// The other three mirror-and-dirty view flags, 0x82ACA0 / 0x82ACA4 / 0x82ACA8 ->
// ctors 0x4CFFE0 / 0x4D01F0 / 0x4D0400, executors 0x4D0130 / 0x4D0340 / 0x4D0550. Same shape as
// allowFreeCam in both ports: setter on SET, stored setting on GET.
BF2_SV_SETTER(allowExternalViews, bool, m_allowExternalViews, setAllowExternalViews)
BF2_SV_SETTER(allowNoseCam,       bool, m_allowNoseCam,       setAllowNoseCam)
BF2_SV_SETTER(hitIndicator,       bool, m_hitIndicator,       setHitIndicator)
// maxPlayers: ConsoleClass665, PE slot 0x82ACAC -> ctor 0x4D0610; ELF executor 0x87C1370.
// Type 0 with argc 0..1 and std::string reply. GET bypasses the effective ranked getter.
BF2_CONSOLE_GETSET_1(maxPlayers, int, svReceiver() != 0, svReceiver()->m_maxPlayers, svMaxPlayersSet, kSvConsoleTag)
// numReservedSlots: ConsoleClass666, 0x82ACB0 -> ctor 0x4D0880 / executor 0x4D09D0 (GET helper
// ). Status-string family. The setter caps the request at getMaxPlayers()/4, and because
// getMaxPlayers has a ranked floor of 16 the effective cap on a ranked server is never below 4.
BF2_CONSOLE_GETSET_1(numReservedSlots, int, svReceiver() != 0, svReceiver()->m_numReservedSlots,
                     svNumReservedSlotsSet, kSvConsoleTag)
// numPlayersNeededToStart: ConsoleClass668, PE slot 0x82ACB4 -> ctor 0x4D0AF0 / exec 0x4D0C40;
// ELF registration 0x87B109A / executor 0x87C22A0. Retail SET is a raw field write; GET uses
// the effective ranked getter. The helper keeps that raw write.
BF2_CONSOLE_PROPERTY_FN(numPlayersNeededToStart, int, svReceiver() != 0,
                        svReceiver()->getNumPlayersNeededToStart(),
                        svNumPlayersNeededToStartSet, kSvConsoleTag)
// > ctor 0x4D0CE0 / executor 0x4D0E30. Raw float both ways, no clamp and no accessor -
// the value is bit-copied out of the argument static exactly as the executor does it.
BF2_SV_FIELD(notEnoughPlayersRestartDelay, float, m_notEnoughPlayersRestartDelay)
// > ctor 0x4D0EE0 / executor 0x4D1030. Raw int both ways.
BF2_SV_FIELD(startDelay, int, m_startDelay)
// > ctor 0x4D10D0 / executor 0x4D1220. SET goes through setEndDelay, whose floor of 10
// is why a config asking for less still ends rounds at ten seconds. GET shows the stored value,
// so a `sv.endDelay 5` followed by a read reports 10 - the clamp is visible from the console.
BF2_SV_SETTER(endDelay, int, m_endDelay, setEndDelay)
//  / 0x82ACC8 -> ctors 0x4D12C0 / 0x4D14D0, executors 0x4D1410 / 0x4D1620. Ranked-override
// getters on GET (15.0f each while ranked), raw field writes on SET.
BF2_SV_GETTER(spawnTime,   float, getSpawnTime,   m_spawnTime)
BF2_SV_GETTER(manDownTime, float, getManDownTime, m_manDownTime)
// > ctor 0x4D16E0 / executor 0x4D1830. setEndOfRoundDelay clamps to [15, 30] - the only
// two-sided clamp among the delay setters.
BF2_SV_SETTER(endOfRoundDelay, int, m_endOfRoundDelay, setEndOfRoundDelay)
// > ctor 0x4D18D0 / executor 0x4D1A20. getTicketRatio returns 100 while ranked.
BF2_SV_GETTER(ticketRatio, int, getTicketRatio, m_ticketRatio)
// > ctor 0x4D1AC0 / executor 0x4D1C10. Raw int both ways.
BF2_SV_FIELD(roundsPerMap, int, m_roundsPerMap)
// > ctor 0x4D1CB0 / executor 0x4D1E00. THE only sv.* property that reaches THE live
// round: setTimeLimit floors at zero, shifts the round's end tick by 30 * delta while playing, and
// broadcasts a BeginRoundEvent so connected clients re-sync their countdown. GET is the raw field.
BF2_SV_SETTER(timeLimit, int, m_timeLimit, setTimeLimit)
// > ctor 0x4D1EA0 / executor 0x4D1FF0. Raw int both ways - no round-side effect, unlike
// its neighbour.
BF2_SV_FIELD(scoreLimit, int, m_scoreLimit)
// The four friendly-fire percentages, 0x82ACE0..0x82ACEC -> ctors 0x4D2090 / 0x4D2290 / 0x4D2490 /
// executors 0x4D21E0 / 0x4D23E0 / 0x4D25E0 / 0x4D27E0. No setters exist; the [0, 100]
// clamp lives in the generated executor itself and all four are byte-identical bar the offset.
BF2_SV_CLAMPED(soldierFriendlyFire,       int, m_soldierFriendlyFire,       0, 100)
BF2_SV_CLAMPED(vehicleFriendlyFire,       int, m_vehicleFriendlyFire,       0, 100)
BF2_SV_CLAMPED(soldierSplashFriendlyFire, int, m_soldierSplashFriendlyFire, 0, 100)
BF2_SV_CLAMPED(vehicleSplashFriendlyFire, int, m_vehicleSplashFriendlyFire, 0, 100)
//  / 0x82ACF4 -> ctors 0x4D2890 / 0x4D2A80, executors 0x4D29E0 / 0x4D2BD0. Raw both ways:
// neither the enable flag nor the kick threshold is mirrored into ServerInfo.
BF2_SV_FIELD(tkPunishEnabled,   bool, m_tkPunishEnabled)
BF2_SV_FIELD(tkNumPunishToKick, int,  m_tkNumPunishToKick)
// > ctor 0x4D2C70 / executor 0x4D2DC0. The console name says ByDefault and the field is
// m_tkPunishDefault; the setter mirrors it into ServerInfo and marks the block dirty.
BF2_SV_SETTER(tkPunishByDefault, bool, m_tkPunishDefault, setTKPunishByDefault)
// > ctor 0x4D2E80 / executor 0x4D2FD0. setVotingEnabled is the one mirror that
// normalises its byte (setnz) before publishing it.
BF2_SV_SETTER(votingEnabled, bool, m_votingEnabled, setVotingEnabled)
//  / 0x82AD04 -> ctors 0x4D3090 / 0x4D3280, executors 0x4D31E0 / 0x4D33D0. Raw both ways.
BF2_SV_FIELD(voteTime,            int, m_voteTime)
BF2_SV_FIELD(minPlayersForVoting, int, m_minPlayersForVoting)
// > ctor 0x4D3470 / executor 0x4D35C0. Mirror-and-dirty.
BF2_SV_SETTER(teamVoteOnly, bool, m_teamVoteOnly, setTeamVoteOnly)
// voipEnabled: PE slot 0x82AD0C -> ctor 0x4D3680 / executor 0x4D37D0; direct bool field. The rest
// of the VoIP block (0x82AD10..0x82AD28) is raw both ways too - not one of them has a setter, so
// none of them is mirrored into ServerInfo or refused while the server runs.
BF2_SV_FIELD(voipEnabled,        bool,        m_voipEnabled)
BF2_SV_FIELD(voipServerRemote,   bool,        m_voipServerRemote)
BF2_SV_FIELD(voipServerRemoteIP, std::string, m_voipServerRemoteIP)
BF2_SV_FIELD(voipServerPort,     int,         m_voipServerPort)
BF2_SV_FIELD(voipBFClientPort,   int,         m_voipBFClientPort)
BF2_SV_FIELD(voipBFServerPort,   int,         m_voipBFServerPort)
BF2_SV_FIELD(voipSharedPassword, std::string, m_voipSharedPassword)
BF2_SV_FIELD(voipQuality,        int,         m_voipQuality)
// gameSpyPort: ConsoleClass705. ELF registration 0x87AED8B / executor 0x87CD540;
// PE slot 0x82AD2C -> ctor 0x4D46D0 / executor 0x4D4820. Signed int +0xA8 ELF / +0x168 PE.
// No range, narrowing, dirty notification or running-state guard belongs to this binding.
BF2_SV_FIELD(gameSpyPort, int, m_gameSpyPort)
// > ctor 0x4D48C0 / executor 0x4D4A10. Raw bool.
BF2_SV_FIELD(allowNATNegotiation, bool, m_allowNATNegotiation)
// interfaceIP: ConsoleClass707. ELF registration 0x87AEB24 / executor 0x87CE1A0;
// PE slot 0x82AD34 -> ctor 0x4D4AB0 / executor 0x4D4BA0. String +0xA4 ELF / +0x14C PE.
// GameSpyBackend copies it when constructed; a later SET does not rebind the existing socket.
BF2_SV_FIELD(interfaceIP, std::string, m_interfaceIP)
//  / 0x82AD3C -> ctors 0x4D4CF0 / 0x4D4EF0, executors 0x4D4E40 / 0x4D5040. Raw both ways.
BF2_SV_FIELD(timeBeforeRestartMap, float, m_timeBeforeRestartMap)
BF2_SV_FIELD(autoBalanceTeam,      bool,  m_autoBalanceTeam)
// > ctor 0x4D50E0 / executor 0x4D5230. getTeamRatioPercent returns 100.0f while ranked.
BF2_SV_GETTER(teamRatioPercent, float, getTeamRatioPercent, m_teamRatioPercent)
// The coop trio, 0x82AD44 / 0x82AD48 / 0x82AD4C -> ctors 0x4D52F0 / 0x4D5500 / 0x4D56F0,
// executors 0x4D5440 / 0x4D5650 / 0x4D5840. All three GET through ranked-overriding accessors
// (50.0f / 16 / 50.0f while ranked). The two floats clamp in the binding; the count has a real
// setter which clamps to [1, 48] and republishes into the "GeneralSettings" singleton.
BF2_SV_GETTER_CLAMPF(coopBotRatio,      getCoopBotRatio,      m_coopBotRatio,       0.0f, 100.0f)
BF2_CONSOLE_PROPERTY(coopBotCount, int, svReceiver(), setCoopBotCount, getCoopBotCount, kSvConsoleTag)
BF2_SV_GETTER_CLAMPF(coopBotDifficulty, getCoopBotDifficulty, m_coopBotDifficulty, 10.0f, 100.0f)
// noVehicles: ConsoleClass718, 0x82AD50 -> ctor 0x4D5900 / executor 0x4D5A50. Declared "float",
// means bool, and swallows its setter's refusal string - see svNoVehiclesSet above.
BF2_CONSOLE_PROPERTY_FN(noVehicles, float, svReceiver() != 0,
                        static_cast<float>(static_cast<unsigned char>(svReceiver()->getNoVehicles())),
                        svNoVehiclesSet, kSvConsoleTag)
// The demo block, 0x82AD54..0x82AD64 -> ctors 0x4D5B10 / 0x4D5D00 / 0x4D5F80 / 0x4D61C0 / 0x4D6400.
// Raw except demoQuality, whose executor clamps to [1, 10] the same way the friendly-fire four do.
BF2_SV_FIELD(autoRecord,      bool,        m_autoRecord)
BF2_SV_FIELD(demoIndexURL,    std::string, m_demoIndexURL)
BF2_SV_FIELD(demoDownloadURL, std::string, m_demoDownloadURL)
BF2_SV_FIELD(autoDemoHook,    std::string, m_autoDemoHook)
BF2_SV_CLAMPED(demoQuality,   int,         m_demoQuality, 1, 10)
// ..0x82AD74 -> ctors 0x4D6610 / 0x4D6850 / 0x4D6A90 / 0x4D6CD0. Raw std::string both ways.
BF2_SV_FIELD(adminScript,      std::string, m_adminScript)
BF2_SV_FIELD(sponsorText,      std::string, m_sponsorText)
BF2_SV_FIELD(sponsorLogoURL,   std::string, m_sponsorLogoURL)
BF2_SV_FIELD(communityLogoURL, std::string, m_communityLogoURL)
// The radio spam limits, 0x82AD78..0x82AD80 -> ctors 0x4D6F10 / 0x4D7100 / 0x4D72F0. All three go
// through mirror-and-dirty setters; all three GET the stored field. The console property is
// spelled radioBlockedDurationTime while the field it reaches is m_radioBlockedDuration.
BF2_SV_SETTER(radioSpamInterval,        int, m_radioSpamInterval,     setRadioSpamInterval)
BF2_SV_SETTER(radioMaxSpamFlagCount,    int, m_radioMaxSpamFlagCount, setRadioMaxSpamFlagCount)
BF2_SV_SETTER(radioBlockedDurationTime, int, m_radioBlockedDuration,  setRadioBlockedDurationTime)
//  / 0x82AD88 -> ctors 0x4D74E0 / 0x4D76D0, executors 0x4D7630 / 0x4D7820. Both GET through
// compound accessors and SET raw: getUseGlobalRank is `ranked && internet && field`, and
// getUseGlobalUnlocks is `ranked || (internet && field)`. So on a LAN server both report false (rank)
// and false (unlocks) whatever the config said, and the console shows that rather than the setting.
BF2_SV_GETTER(useGlobalRank,    bool, getUseGlobalRank,    m_useGlobalRank)
BF2_SV_GETTER(useGlobalUnlocks, bool, getUseGlobalUnlocks, m_useGlobalUnlocks)
// > ctor 0x4D78C0 / executor 0x4D7A10. Its setter mirrors into ServerInfo but is the
// ONE mirror in the class that does NOT mark the block dirty - reproduced, not fixed.
BF2_SV_SETTER(friendlyFireWithMines, bool, m_friendlyFireWithMines, setFriendlyFireWithMines)
BF2_CONSOLE_OBJECT("sv", 2, 0)
// ranked: PE slot 0x82AD94 -> ctor 0x4D7AD0 / executor 0x4D7C20; ELF executor 0x87D7080.
// The property uses the effective ranked getter and the recovered gated setter.
BF2_CONSOLE_PROPERTY(ranked, bool, svReceiver(), setRanked, getRanked, kSvConsoleTag)
// punkBuster: PE slot 0x82AD98 -> ctor 0x4D7CE0 / executor 0x4D7E30. SET writes the raw field;
// GET also considers internet/ranked through getSvPunkBuster().
BF2_CONSOLE_PROPERTY_FN(punkBuster, bool, svReceiver() != 0,
                        svReceiver()->getSvPunkBuster(), svPunkBusterSet, kSvConsoleTag)
BF2_CONSOLE_OBJECT("maplist", 1, 0)
// maplist.load runs through the write receiver, maplist.save through the read receiver,
// matching the shipped executors' gates.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(load, mapListLoad, bool,
                                MapList::consoleWriteAccess() != 0, kMapListConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(save, mapListSave, bool,
                                MapList::consoleReadAccess() != 0, kMapListConsoleTag)
// ELF 0x087D83C0; BF2.exe 0x0042F339; dedicated PE 0x004D8170: own SET input, borrow GET.
BF2_CONSOLE_PROPERTY_FN_VALUE(configFile, std::string, MapList::consoleReadAccess() != 0,
                        mapListGetConfigFile(), mapListSetConfigFile, kMapListConsoleTag)
// maplist.mapCount - entry count, gated on the read receiver.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(mapCount, mapListMapCount, int,
                                MapList::consoleReadAccess() != 0, kMapListConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(currentMap, mapListCurrentMap, int,
                                MapList::consoleReadAccess() != 0, kMapListConsoleTag)
// maplist.clear - empties the rotation through the write receiver.
BF2_CONSOLE_METHOD_0_RET_ACTIVE(clear, mapListClear, bool,
                                MapList::consoleWriteAccess() != 0, kMapListConsoleTag)
// maplist.remove - drops an entry by index; success is reported as 1.
BF2_CONSOLE_METHOD_1_RET_ACTIVE(remove, mapListRemove, int,
                                MapList::consoleWriteAccess() != 0, int, kMapListConsoleTag)
BF2_CONSOLE_METHOD_0_RET_ACTIVE(list, mapListList, std::string,
                                MapList::consoleReadAccess() != 0, kMapListConsoleTag)
// mapList.append takes a map, mode, and optional size, returning success.
// Omitting the size records zero; it does not select a default map size.
BF2_CONSOLE_METHOD_2_3_RET_ACTIVE(append, mapListAppend, bool,
                                  MapList::consoleWriteAccess() != 0,
                                  std::string, std::string, int, 0,
                                  kMapListConsoleTag)
// maplist.insert - index, map, mode and optional size; the size defaults to zero.
BF2_CONSOLE_METHOD_3_4_RET_ACTIVE(insert, mapListInsert, bool,
                                  MapList::consoleWriteAccess() != 0,
                                  int, std::string, std::string, int, 0, kMapListConsoleTag)
} } // namespace dice::hfe

BF2_CONSOLE_OBJECT("maplist", 1, 0)
#undef BF2_SV_FIELD
#undef BF2_SV_FIELD_AS
#undef BF2_SV_SETTER
#undef BF2_SV_GETTER
#undef BF2_SV_CLAMPED
#undef BF2_SV_GETTER_CLAMPF
