// Dedicated-server status display. Output order, screen coordinates, and optional
// service checks define the display layout. [INFERRED] File placement.

#include "StatusMonitor.h"
#include "../PunkBuster/PbGlue.h"
#include "StatusMonitorImpl.h"

#include "../../IO/Network/ProtocolLayer/NetServer.h"
#include "../../IO/Network/NetworkStats.h"   // actual aggregate layout, including native STL members

#include <list>
#include <string>
#include <vector>
#include <sstream>

#include "../GameServer/ServerSettings.h"   // m_serverName +0x04, m_internet +0x0C, m_roundsPerMap +0x74
#include "../../IO/Console/Console.h"       // OldConsole::getLines, and the mainConsole singleton
#include "../MapList.h"                     // the mapList singleton, at its real type
#include "../IGame.h"                       // real IGame - `game` carries its real type
#include "../../Core/SettingsRepostitory.h" // real repository - ditto `settings`
#include "../GameLogic/ServerGameLogic.h"   // getCurrentLevel / getGameStatus / m_roundsPlayed
#include "../IGameServer.h"                 // THE interface, NOT GameServer - see update()
#include "../../Core/SimulationTickRate.h"   // [CHOSEN, not recovered] shared simulation tick-rate constants
#include "../Objects/IPlayer.h"                         // [CHOSEN, not recovered] expanded screen
#include "../../Scene/Object/PlayerManager.h"           //   - the per-team player tables
#include "../../Scene/Object/PlayerScoreData.h"         //   - score, kills, deaths
#include "../GameLogic/ScoreSystem/ScoreManager.h"      //   - team tickets
#include "ServerStatusFeed.h"                           //   - kill feed and chat history
#include "StatusWindowSettings.h"                       //   - openbf2.sv.statusWindow.* switches
#include "../Objects/Game/ControlPoint.h"                //   - flag owners
#include "../Objects/ControlPointTemplate.h"            //   - flag names, bases left out
#include <map>
#include <chrono>                                         //   - uptime and the slowest frame
#include <cstdio>
#if defined(_WIN32)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>                                    //   - process memory (GetProcessMemoryInfo)
#  include <psapi.h>
#  pragma comment(lib, "psapi.lib")
#else
#  include <unistd.h>                                     //   - process memory (/proc/self/statm)
#endif

// These declarations have global scope; the PunkBuster query uses C linkage.
std::string getTimeString(unsigned int seconds);
extern "C" bool isPbSvEnabled();   // Game/PunkBuster/PbServer.cpp

// formatString is declared with the rest of the free functions further down, inside dice::hfe;
// getTimeString sits above that block (it is global, and the ELF puts it below the ctor), so it
// needs the declaration here.
namespace dice { namespace hfe { std::string formatString(const char* fmt, ...); } }

// Formats unsigned seconds as hours, minutes, and seconds. Hours wrap to zero at
// 100; negative values converted by callers become large unsigned times.
std::string getTimeString(unsigned int seconds)
{
    unsigned int hours   = seconds / 3600u;
    unsigned int rest    = seconds - hours * 3600u;
    unsigned int minutes = rest / 60u;
    unsigned int secs    = rest - minutes * 60u;

    if (hours   >= 100u) hours   = 0u;
    if (minutes >=  60u) minutes = 0u;
    if (secs    >=  60u) secs    = 0u;

    return dice::hfe::formatString("%02d:%02d:%02d", hours, minutes, secs);
}

namespace dice {
namespace hfe {

extern SettingsRepostitory* settings;
extern IGame*               game;

// [CHOSEN] Partial class declarations retain the exact external symbol signatures.
// Do not include them with the complete class definitions; replace them with shared
// headers when this translation unit can use those definitions.
class BF2Engine { public: float getAverageFPS() const; };

// Global declarations must retain their defining types for MSVC symbol identity.
class IGameLogic;
extern IGameLogic* gameLogic;               // ds:0x8ACBFA0, as declared in BF2Engine.cpp
extern BF2Engine*  bf2Engine;               // ds:0x8AACBD8
extern const unsigned int IID_IGameServer;

std::string formatString(const char* fmt, ...);
void        setLowerCase(std::string&);
namespace WorldPref { int getTickCount(); }
namespace BuildNrUtil { const char* getBuildNrString(); }

// Shared monitor strings have translation-unit lifetime.
namespace {

// . Empty at static-init time; filled by the constructor below. [INFERRED] name.
std::string g_versionString;

// . Built at static-init from asc_8893700, which is exactly 79 '-' characters - measured,
// not assumed. 79 rather than 80 keeps ncurses from wrapping the cursor onto the next row when the
// line is written at column 0 of an 80-column terminal. [INFERRED] name.
const std::string g_separator(79, '-');

} // anonymous namespace


// Almost all of that is one inlined ostringstream. The whole constructor is: make the platform
// backend, and cache the version banner.
StatusMonitor::StatusMonitor()
    : m_impl(StatusMonitorImpl::createInstance())
{
    std::ostringstream version;
    // [CHOSEN, not recovered] Display the native port's architecture.
    // Keep the shipped x86 suffix; only the status screen gains the native bitness.
    // BuildNrUtil's shared protocol/build number remains unchanged.
    version << "v" << BuildNrUtil::getBuildNrString()
            << (sizeof(void*) == 8 ? "(x86-64)" : "(IA-32)");
    g_versionString.assign(version.str());              // std::string::assign into ds:0x8AACC44

    // No space before the suffix: the shipped literal at 0x8146EEE is "(IA-32)".
    // BuildNrUtil::getBuildNrString is recovered and has no trailing space.
}

//  (D1) / 0x8147030 (D2), 29 bytes each - a null test, a virtual delete, a return.
StatusMonitor::~StatusMonitor()
{
    delete m_impl;
}

namespace world { extern IBase* scoreManager; }   // Core/Globals.cpp's shared storage

// [CHOSEN, not recovered] The expanded status screen, an OpenBF2 mod feature. Below the retail header
// it adds a team line (tickets, players and bots per team, and the ticket leader), a flag line
// (owner counts and ticket bleed), the round's longest kill and headshot, a server line (uptime, rounds, memory,
// slowest frame), and on a console
// of at least kExpandedMinWidth x kExpandedMinHeight it splits the space under the separator into
// per-team player tables on the left, the kill feed and chat (Game/Main/ServerStatusFeed.h) on the
// right, and the newest console lines at the bottom. A smaller console keeps the retail layout plus
// the team line. Net-graph mode (GSShowNetGraph) is left as it was.
namespace {

const int kExpandedMinWidth   = 120;
const int kExpandedMinHeight  = 30;
const int kExpandedConsoleRows = 10;   // console lines kept under the expanded panels

int teamTickets(int team)
{
    if (!world::scoreManager)
        return 0;
    world::TeamScore* const score =
        static_cast<world::IScoreManager*>(world::scoreManager)->getTeamScore(team);
    return score ? score->m_tickets : 0;
}

std::string teamName(ServerGameLogic* logic, int team)
{
    const std::string& name = logic->getTeamName(team);
    return name.empty() ? formatString("Team %d", team) : name;
}

// Cuts text to width columns, or pads it with spaces to exactly width columns.
std::string fitColumn(const std::string& text, int width)
{
    if (width <= 0)
        return std::string();
    std::string out = text.substr(0, (std::string::size_type)width);
    out.resize((std::string::size_type)width, ' ');
    return out;
}

// "US: 412 tickets, 12 players (10 bots)   MEC: 380 tickets, 11 players (11 bots)   Leader: US +32"
std::string teamSummaryLine(ServerGameLogic* logic)
{
    std::ostringstream o;
    for (int team = 1; team <= 2; ++team)
    {
        int players = 0, bots = 0;
        if (world::playerManager)
        {
            const std::list<world::IPlayer*> list = world::playerManager->getPlayers(team);
            for (std::list<world::IPlayer*>::const_iterator it = list.begin(); it != list.end(); ++it)
            {
                ++players;
                if ((*it)->getIsAIPlayer())
                    ++bots;
            }
        }
        o << teamName(logic, team) << ": " << teamTickets(team) << " tickets, "
          << players << " players (" << bots << " bots)   ";
    }
    const int lead = teamTickets(1) - teamTickets(2);
    if (lead == 0)
        o << "Leader: tied";
    else
        o << "Leader: " << teamName(logic, lead > 0 ? 1 : 2) << " +" << (lead > 0 ? lead : -lead);
    return o.str();
}

// "Flags: US=3 Neutral=2 CH=5   Bleed: CH 0.50/s (30/min)"
// Capturable flags only (a control point that can change team); bases are left out. Bleed is the
// rate the game mode script set (ServerGameLogic::getTicketChangePerSecond); a negative rate drains.
std::string flagLine(ServerGameLogic* logic)
{
    int count[3] = { 0, 0, 0 };   // [0] neutral, [1] team 1, [2] team 2
    typedef std::map<unsigned int, world::IObject*> ControlPointMap;
    ControlPointMap* const points = logic->getControlPointMap();
    if (points)
    {
        for (ControlPointMap::iterator it = points->begin(); it != points->end(); ++it)
        {
            world::IObject* const object = it->second;
            if (!object)
                continue;
            const world::ControlPointTemplate* const cpTemplate =
                static_cast<const world::ControlPointTemplate*>(object->getTemplate());
            if (!cpTemplate || cpTemplate->getUnableToChangeTeam())
                continue;
            const int team = static_cast<world::ControlPoint*>(object)->getTeam();
            ++count[team == 1 ? 1 : team == 2 ? 2 : 0];
        }
    }

    std::ostringstream o;
    o << "Flags: " << teamName(logic, 1) << '=' << count[1] << " Neutral=" << count[0] << ' '
      << teamName(logic, 2) << '=' << count[2];

    o << "   Bleed: ";
    bool any = false;
    for (int team = 1; team <= 2; ++team)
    {
        const float rate = logic->getTicketChangePerSecond(team);
        if (rate < 0.0f)
        {
            o << (any ? ", " : "") << teamName(logic, team)
              << formatString(" %.2f/s (%.0f/min)", -rate, -rate * 60.0f);
            any = true;
        }
    }
    if (!any)
        o << "none";
    return o.str();
}

typedef std::chrono::steady_clock StatusClock;

// Server-wide figures for the "Server:" line. Each costs one clock read per frame (the slowest frame)
// or one counter step per round; the memory figure is read at most every five seconds.
struct ServerVitals
{
    StatusClock::time_point started;
    StatusClock::time_point lastFrame;
    bool   haveFrame;
    double windowMax;          // slowest frame interval in the running ten-second window, seconds
    double shownMax;           // the last finished window's slowest frame
    StatusClock::time_point windowStart;
    int    roundsStarted;      // rounds that reached [playing] since the server started
    int    lastStatus;
    double memoryMb;
    StatusClock::time_point memoryRead;
    bool   haveMemory;
};

ServerVitals& vitals()
{
    static ServerVitals v;
    static bool init = false;
    if (!init)
    {
        init = true;
        v.started = v.lastFrame = v.windowStart = v.memoryRead = StatusClock::now();
        v.haveFrame = false;
        v.windowMax = v.shownMax = 0.0;
        v.roundsStarted = 0;
        v.lastStatus = -1;
        v.memoryMb = 0.0;
        v.haveMemory = false;
    }
    return v;
}

double secondsBetween(StatusClock::time_point from, StatusClock::time_point to)
{
    return std::chrono::duration<double>(to - from).count();
}

// Called once per frame, before the redraw throttle: one clock read.
void noteFrame()
{
    ServerVitals& v = vitals();
    const StatusClock::time_point now = StatusClock::now();
    if (v.haveFrame)
    {
        const double interval = secondsBetween(v.lastFrame, now);
        if (interval > v.windowMax)
            v.windowMax = interval;
    }
    v.lastFrame = now;
    v.haveFrame = true;
    if (secondsBetween(v.windowStart, now) >= 10.0)
    {
        v.shownMax = v.windowMax;
        v.windowMax = 0.0;
        v.windowStart = now;
    }
}

// Resident memory of the server process in MB, re-read at most every five seconds.
double processMemoryMb()
{
    ServerVitals& v = vitals();
    const StatusClock::time_point now = StatusClock::now();
    if (v.haveMemory && secondsBetween(v.memoryRead, now) < 5.0)
        return v.memoryMb;
    v.memoryRead = now;
    v.haveMemory = true;
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS counters;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        v.memoryMb = static_cast<double>(counters.WorkingSetSize) / (1024.0 * 1024.0);
#else
    if (std::FILE* statm = std::fopen("/proc/self/statm", "r"))
    {
        unsigned long size = 0, resident = 0;
        if (std::fscanf(statm, "%lu %lu", &size, &resident) == 2)
            v.memoryMb = static_cast<double>(resident) * static_cast<double>(sysconf(_SC_PAGESIZE))
                       / (1024.0 * 1024.0);
        std::fclose(statm);
    }
#endif
    return v.memoryMb;
}

// Counts round starts and clears the round records (Game/Main/ServerStatusFeed.h) when a round
// reaches [playing] from anything but a pause.
void noteGameStatus(int status)
{
    ServerVitals& v = vitals();
    if (status == 1 && v.lastStatus != 1 && v.lastStatus != 4)
    {
        ++v.roundsStarted;
        status_feed::resetRound();
    }
    v.lastStatus = status;
}

// "Server: up 02:13:45  rounds 7  memory 812 MB  slowest frame 9.4 ms (10 s)"
std::string serverLine()
{
    ServerVitals& v = vitals();
    const unsigned int up = static_cast<unsigned int>(secondsBetween(v.started, StatusClock::now()));
    std::ostringstream o;
    o << "Server: up " << formatString("%02u:%02u:%02u", up / 3600u, (up / 60u) % 60u, up % 60u)
      << "  rounds " << v.roundsStarted
      << formatString("  memory %.0f MB  slowest frame %.1f ms (10 s)", processMemoryMb(),
                      v.shownMax * 1000.0);
    return o.str();
}

std::string describeLongest(ServerGameLogic* logic, const char* title, const status_feed::LongestKill& k)
{
    std::ostringstream o;
    o << title << ": ";
    if (k.metres < 0.0f)
        o << "none yet";
    else
        o << teamName(logic, k.killerTeam) << ' ' << k.killer << formatString(" %.0f m", k.metres)
          << " [" << k.weapon << "] " << k.victim;
    return o.str();
}

// "Longest kill: US Lauvhjell 412 m [usrif_m24] Bot12   Longest headshot: MEC Bot3 187 m [...] Bot7"
std::string roundRecordLine(ServerGameLogic* logic)
{
    return describeLongest(logic, "Longest kill", status_feed::longestKill()) + "   "
         + describeLongest(logic, "Longest headshot", status_feed::longestHeadshot());
}

// One team's player table, sorted by score, in rows [top, bottom) and columns [x, x + width).
// Humans are marked with '*' because coop servers are mostly bots; dead players with 'x'.
void drawTeamTable(StatusMonitorImpl* impl, ServerGameLogic* logic, int team,
                   int x, int width, int top, int bottom)
{
    if (bottom <= top || width < 24)
        return;

    // Columns: marker(2) name(...) score(6) kills(5) deaths(5) ping(5).
    const int nameWidth = width - 2 - 6 - 5 - 5 - 5 - 1;
    impl->outputString(x, top, fitColumn(formatString("%s (%d)", teamName(logic, team).c_str(),
                                                      teamTickets(team)), 2 + nameWidth)
                               + formatString("%6s%5s%5s%5s", "Score", "K", "D", "Ping"));

    if (!world::playerManager)
        return;
    const std::list<world::IPlayer*> players = world::playerManager->getPlayersSortedByScore(team);
    const int rows = bottom - top - 1;
    int row = 0;
    int shown = 0;
    for (std::list<world::IPlayer*>::const_iterator it = players.begin();
         it != players.end(); ++it, ++shown)
    {
        if (row == rows - 1 && (int)players.size() - shown > 1)
        {
            impl->outputString(x, top + 1 + row,
                               formatString("  ... %d more", (int)players.size() - shown));
            return;
        }
        if (row >= rows)
            return;

        world::IPlayer* const player = *it;
        const world::PlayerScoreData* const sd = player->getScoreData();
        std::string marker = player->getIsAIPlayer() ? " " : "*";
        marker += player->getIsAlive() ? ' ' : 'x';
        // Kills and deaths are the scoreboard's +0x14 / +0x10 (Menu/ISwiffHost.h).
        impl->outputString(x, top + 1 + row,
                           marker + fitColumn(player->getName(), nameWidth)
                           + formatString("%6d%5d%5d%5u", sd ? sd->m_score : 0, sd ? sd->m_field14 : 0,
                                          sd ? sd->m_field10 : 0,
                                          player->getIsAIPlayer() ? 0u : player->getPing()));
        ++row;
    }
}

// A titled list of the newest lines in rows [top, bottom) and columns [x, x + width).
void drawLinePanel(StatusMonitorImpl* impl, const char* title, const std::vector<std::string>& lines,
                   int x, int width, int top)
{
    impl->outputString(x, top, fitColumn(title, width));
    for (std::vector<std::string>::size_type i = 0; i < lines.size(); ++i)
        impl->outputString(x, top + 1 + (int)i, fitColumn(lines[i], width));
}

// [CHOSEN, not recovered] Word-wraps each entry to width columns (continuation rows indented two
// spaces) and keeps the newest `rows` rows, so a long chat line stays readable instead of being cut.
void wrapNewest(const std::vector<std::string>& entries, int width, std::size_t rows,
                std::vector<std::string>& out)
{
    out.clear();
    if (width < 8 || rows == 0)
        return;
    const std::string indent("  ");
    for (std::vector<std::string>::size_type i = 0; i < entries.size(); ++i)
    {
        std::string rest = entries[i];
        bool first = true;
        while (!rest.empty())
        {
            const std::string::size_type room = (std::string::size_type)width - (first ? 0 : indent.size());
            if (rest.size() <= room)
            {
                out.push_back((first ? "" : indent) + rest);
                break;
            }
            std::string::size_type cut = rest.rfind(' ', room);
            if (cut == std::string::npos || cut < room / 2)
                cut = room;                                  // no sensible space: hard break
            out.push_back((first ? "" : indent) + rest.substr(0, cut));
            const std::string::size_type next = rest.find_first_not_of(' ', cut);
            rest = next == std::string::npos ? std::string() : rest.substr(next);
            first = false;
        }
    }
    if (out.size() > rows)
        out.erase(out.begin(), out.begin() + (out.size() - rows));
}

} // anonymous namespace

void StatusMonitor::update(bool duringLoad)
{
    // vtable +0x08. Returns false on the 0.5 s throttle, true on a keypress or on the timer expiring.
    // Everything below is skipped when it says no.
    noteFrame();   // [CHOSEN, not recovered] expanded screen: the slowest frame, one clock read

    if (!m_impl->shouldUpdate(duringLoad))
        return;

    // Only server interfaces supply the central status display. Retain queryInterface's
    // adjusted IGameServer pointer; treating it as a GameServer pointer would apply the
    // secondary-base adjustment twice.
    ServerGameLogic* svGameLogic     = 0;
    IGameServer*     gameSvInterface = 0;
    if (gameLogic && game)
    {
        gameSvInterface = (IGameServer*)game->queryInterface(IID_IGameServer);   // IGame vt +0x0C
        if (gameSvInterface)
            svGameLogic = (ServerGameLogic*)gameLogic;
    }

    const MapList::Entry* entry = 0;
    if (svGameLogic)
        entry = mapList->getEntry(svGameLogic->getCurrentLevel());

    // "mods/bf2" -> "bf2". Lowercase first, then erase everything up to AND including the first '/'.
    // The original clamps the erase length to the string size before calling replace, which only
    // matters for a path that is a single trailing slash.
    std::string modDir = settings->stringGet("GSModDirectory", "mods/bf2");
    setLowerCase(modDir);
    const std::string::size_type slash = modDir.find('/');
    if (slash != std::string::npos)
    {
        std::string::size_type n = slash + 1;
        if (n >= modDir.size())
            n = modDir.size();
        modDir.erase(0, n);
    }

    // vtable +0x10. Retail fetches width and never reads it - every retail column below is a literal.
    // On a terminal narrower than ~84 columns the right-hand fields run off the edge. Faithful. Only
    // the [CHOSEN] expanded panels read width.
    int width = 0, height = 0;
    m_impl->getDimensions(width, height);

    std::string title = "Battlefield 2 Dedicated Server " + g_versionString;
    if (serverSettings->getRanked())
        title.append(" - Official rankings enabled");

    m_impl->clearScreen();                              // vtable +0x0C
    m_impl->outputString(0, 0, title);                  // vtable +0x14

    std::ostringstream o;
    int nextRow;

    if (settings->boolGet("GSShowNetGraph", false))
    {
        // Net-graph mode. Columns 0 and 53.
        m_impl->outputString(0, 1, "Network Statistics");

        o.str(""); o.precision(4); o << "Avg FPS:" << bf2Engine->getAverageFPS();
        m_impl->outputString(53, 1, o.str());

        nextRow = 2;

        // ..8147B1C / PE 422B60..422C91. Preserve all five getNetworkStats calls:
        // presence, read percentages, write percentages, byte rates, packet rates. The first
        // percentage block is read (+34 ELF/+44 PE); the second is write (+40 ELF/+50 PE).
        // The former local shape omitted the vptr/vectors and reversed telemetry directions.
        if (svGameLogic && game->getNetworkStats())
        {
            const float* readPercent = static_cast<const io::BasicNetworkStats*>(
                game->getNetworkStats())->getStreamManagerReadPercent();
            const float* writePercent = static_cast<const io::BasicNetworkStats*>(
                game->getNetworkStats())->getStreamManagerWritePercent();
            m_impl->outputString(0, 2, formatString(
                "SM w[%]: (%2.1f, %2.1f, %2.1f) r[%]: (%2.1f, %2.1f, %2.1f)",
                writePercent[0], writePercent[1], writePercent[2],
                readPercent[0], readPercent[1], readPercent[2]));

            const io::ConnectionStatus& byteRates = static_cast<const io::BasicNetworkStats*>(
                game->getNetworkStats())->getConnectionStatus();
            m_impl->outputString(53, 2, formatString("R:%3.1f S:%3.1f kB/s",
#if defined(_WIN32)
                // /422C26 multiply by the float 0.001f (3A83126F at 78A724),
                // retaining the product until double vararg materialization; ELF divides by 1000.
                static_cast<double>(byteRates.bytesReceivedPerSecond) * 0.001f,
                static_cast<double>(byteRates.bytesSentPerSecond) * 0.001f));
#else
                byteRates.bytesReceivedPerSecond / 1000.0, byteRates.bytesSentPerSecond / 1000.0));
#endif

            const io::ConnectionStatus& packetRates = static_cast<const io::BasicNetworkStats*>(
                game->getNetworkStats())->getConnectionStatus();
            m_impl->outputString(53, 3, formatString("RP:%4.0f SP:%4.0f Pkt/s",
                packetRates.packetsReceivedPerSecond, packetRates.packetsSentPerSecond));

            nextRow = 3;
        }
    }
    else
    {
        // Normal mode. Columns 0, 41 and 61.
        o.str(""); o << '"' << serverSettings->m_serverName << '"';     // +0x04
        m_impl->outputString(0, 1, o.str());

        if (svGameLogic)
        {
            o.str(""); o.precision(4);
            o << "Average FPS:" << bf2Engine->getAverageFPS()
              << " [d:" << gameSvInterface->getNumDroppedFrames()
              << ", o:" << gameSvInterface->getNumOvershotFrames() << "]";
            m_impl->outputString(41, 1, o.str());

            std::string address = "(unknown)";
            int         port    = 0;
            io::NetServer* netServer = gameSvInterface->getNetServer();
            if (netServer)
            {
                address = netServer->getServerAddress();
                // Access the native member by name; original-image offsets are not valid addresses
                // within this source-level NetServer layout.
                port = (int)netServer->m_port;                     // +0x460 in retail
            }

            o.str(""); o << "IP: " << address << " Port: " << port << ' ';
            if (!serverSettings->m_internet)    o << "(LAN)";        // +0x0C
            if (isPbSvEnabled())                o << " (PB)";
            m_impl->outputString(0, 2, o.str());
        }

        o.str(""); o << "Map: ";
        if (entry) o << entry->name;
        m_impl->outputString(41, 2, o.str());

        o.str(""); o << "Game mode: ";
        if (entry)
        {
            // The live map size wins over the map-list entry's, so a server that changed size
            // mid-session shows the size it is actually running, not the one it was listed with.
            o << entry->gameMode << "/"
              << (game ? game->getCurrentMapSize() : entry->mapSize);   // IGame +0x100
        }
        if (serverSettings->getNoVehicles())    o << " (No Vehicles)";
        m_impl->outputString(0, 3, o.str());

        m_impl->outputString(41, 3, "Mod: " + modDir);

        // The original re-reads ds:0x8ACBFA0 here rather than reusing the local; svGameLogic is the
        // same object, already narrowed, and is used instead.
        if (svGameLogic && svGameLogic->getNextStateChangeAtTick())
        {
            // The 30 is a literal in the instruction stream. Another independent witness for
            // BF2's 30 Hz fixed timestep, from a completely different subsystem.
            const int ticks = svGameLogic->getNextStateChangeAtTick() - WorldPref::getTickCount();
            m_impl->outputString(61, 3, "TimeLeft: " + getTimeString((unsigned int)(ticks / tickrate::ticksPerSecond())));
        }

        nextRow = 4;

        if (svGameLogic)
        {
            o.str("");
            o << "Players: " << gameSvInterface->getNumberOfConnectedClients()
              << "/" << serverSettings->getMaxPlayers()
              << " (" << serverSettings->getNumReservedSlots() << " r)"
              << " (" << gameSvInterface->getNumberOfConnectingClients() << " connecting)";
            m_impl->outputString(0, 4, o.str());

            // Transcribed exactly. `remaining` counts down, so the displayed round is
            // roundsPerMap - remaining, and the sentinel for "no round in progress" is remaining
            // == -1 rather than 0. Simplifying this changes what the screen shows.
            const int roundsPerMap = serverSettings->m_roundsPerMap;             // +0x74
            // Compute rounds remaining from the server's completed-round count.
            const int remaining    = roundsPerMap - (svGameLogic->m_roundsPlayed + 1);
            o.str("");
            if (remaining == -1) o << "Round: N/A";
            else                 o << "Round: " << (roundsPerMap - remaining) << "/" << roundsPerMap;
            m_impl->outputString(41, 4, o.str());
        }

        const char* status = "[no game]";
        if (svGameLogic)
        {
            switch (svGameLogic->getGameStatus())
            {
            case 1:  status = "[playing]";      break;
            case 2:  status = "[endgame]";      break;
            case 3:  status = "[pregame]";      break;
            case 4:  status = "[paused]";       break;
            case 5:  status = "[restart]";      break;
            case 6:  status = "[disconnected]"; break;
            default: status = "[unknown]";      break;
            }
        }
        o.str(""); o << "Status: " << status;
        m_impl->outputString(61, 4, o.str());

        // [CHOSEN, not recovered] Expanded status screen: the team and flag lines.
        if (svGameLogic && status_window::getExpanded())
        {
            m_impl->outputString(0, 5, teamSummaryLine(svGameLogic));
            m_impl->outputString(0, 6, flagLine(svGameLogic));
            noteGameStatus(svGameLogic->getGameStatus());
            m_impl->outputString(0, 7, roundRecordLine(svGameLogic));
            std::string server = serverLine();
            if (width < kExpandedMinWidth || height < kExpandedMinHeight)   // the panels need room
                server += formatString("  [window %dx%d, panels need %dx%d]", width, height,
                                       kExpandedMinWidth, kExpandedMinHeight);
            m_impl->outputString(0, 8, server);
            nextRow = 8;
        }
    }

    // The separator, then the console filling everything below it.
    const int separatorRow = nextRow + 1;
    m_impl->outputString(0, separatorRow, g_separator);

    int firstConsoleRow = separatorRow + 1;

    // [CHOSEN, not recovered] Expanded status screen: player tables, kill feed and chat between the
    // separator and the newest console lines, when the console is big enough and a game is running.
    if (svGameLogic && status_window::getExpanded() && !settings->boolGet("GSShowNetGraph", false)
        && width >= kExpandedMinWidth && height >= kExpandedMinHeight)
    {
        const int panelTop    = separatorRow + 1;
        const int panelBottom = height - kExpandedConsoleRows - 1;     // the lower separator's row
        const int leftWidth   = width / 2;
        const int tableWidth  = leftWidth / 2 - 1;
        drawTeamTable(m_impl, svGameLogic, 1, 0, tableWidth, panelTop, panelBottom);
        drawTeamTable(m_impl, svGameLogic, 2, tableWidth + 1, tableWidth, panelTop, panelBottom);

        const int rightX      = leftWidth + 1;
        const int rightWidth  = width - rightX - 1;
        const int panelRows   = panelBottom - panelTop;
        const int killRows    = panelRows / 2 - 1;
        const int chatRows    = panelRows - panelRows / 2 - 1;
        std::vector<std::string> feed;
        status_feed::getKillLines(feed, killRows > 0 ? (std::size_t)killRows : 0u);
        drawLinePanel(m_impl, "Kill feed", feed, rightX, rightWidth, panelTop);
        status_feed::getChatLines(feed, chatRows > 0 ? (std::size_t)chatRows : 0u);
        std::vector<std::string> wrapped;
        wrapNewest(feed, rightWidth, chatRows > 0 ? (std::size_t)chatRows : 0u, wrapped);
        drawLinePanel(m_impl, "Chat", wrapped, rightX, rightWidth, panelTop + panelRows / 2);

        m_impl->outputString(0, panelBottom, std::string((std::string::size_type)(width - 1), '-'));
        firstConsoleRow = panelBottom + 1;
    }
    const int available       = height - firstConsoleRow;

    std::vector<std::string> lines;
    io::mainConsole->getLines(available, lines);        // vtable +0x24

    // bottom-aligned, not top-aligned. The first line goes at height - lines.size(), so the newest
    // line is always on the terminal's last row however little scrollback exists. Writing this as
    // `firstConsoleRow + i` would look right on a full screen and drift on an empty one.
    for (std::vector<std::string>::size_type i = 0; i < lines.size(); ++i)
        m_impl->outputString(0, height - (int)lines.size() + (int)i, lines[i]);

    m_impl->flushToScreen();                            // vtable +0x18
}


} // namespace hfe
} // namespace dice
