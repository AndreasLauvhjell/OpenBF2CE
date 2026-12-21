// [CHOSEN, not recovered] Kill feed and chat history for the expanded dedicated-server status screen.
// See ServerStatusFeed.h.

#include "ServerStatusFeed.h"

#include "../IGameLogic.h"      // gameLogic->getTeamName

#include <cstdio>
#include <ctime>
#include <deque>

namespace dice {
namespace hfe {
namespace status_feed {

namespace {

// Large enough to fill a tall console twice over; older lines are dropped first.
const std::size_t kMaxLines = 200;

std::deque<std::string>& killLines()
{
    static std::deque<std::string> lines;
    return lines;
}

std::deque<std::string>& chatLines()
{
    static std::deque<std::string> lines;
    return lines;
}

// Local wall-clock time as HH:MM:SS, so a line can be matched against the server log.
std::string clockStamp()
{
    const std::time_t now = std::time(0);
    const std::tm* local = std::localtime(&now);
    char buffer[16] = "--:--:--";
    if (local)
        std::strftime(buffer, sizeof(buffer), "%H:%M:%S", local);
    return buffer;
}

// The team's short name ("US", "MEC", ...), or "--" when there is no team or no game logic.
std::string teamTag(int team)
{
    if (team <= 0 || !gameLogic)
        return "--";
    const std::string& name = gameLogic->getTeamName(team);
    return name.empty() ? std::string("--") : name;
}

LongestKill& record(bool headshot)
{
    static LongestKill kill = { -1.0f, std::string(), 0, std::string(), std::string() };
    static LongestKill head = { -1.0f, std::string(), 0, std::string(), std::string() };
    return headshot ? head : kill;
}

void offer(LongestKill& best, float metres, const std::string& killer, int killerTeam,
           const std::string& victim, const std::string& weapon)
{
    if (metres <= best.metres)
        return;
    best.metres = metres;
    best.killer = killer;
    best.killerTeam = killerTeam;
    best.victim = victim;
    best.weapon = weapon;
}

void push(std::deque<std::string>& lines, const std::string& line)
{
    lines.push_back(line);
    while (lines.size() > kMaxLines)
        lines.pop_front();
}

void copyNewest(const std::deque<std::string>& lines, std::vector<std::string>& out,
                std::size_t maxLines)
{
    out.clear();
    const std::size_t count = lines.size() < maxLines ? lines.size() : maxLines;
    out.reserve(count);
    for (std::size_t i = lines.size() - count; i < lines.size(); ++i)
        out.push_back(lines[i]);
}

} // anonymous namespace

void addKill(const std::string& killer, int killerTeam, const std::string& victim, int victimTeam,
             const std::string& weapon, bool teamKill, float metres, bool headshot)
{
    std::string line = clockStamp() + ' ';
    if (killer.empty() || killer == victim)
    {
        line += teamTag(victimTeam) + ' ' + victim + " died";
    }
    else
    {
        line += teamTag(killerTeam) + ' ' + killer + " [" + (weapon.empty() ? "?" : weapon) + "] "
              + teamTag(victimTeam) + ' ' + victim;
        if (metres >= 0.0f)
        {
            char distance[32];
            std::sprintf(distance, " %.0f m", metres);
            line += distance;
        }
        if (headshot)
            line += " HS";
        if (teamKill)
            line += " (TK)";
        else if (metres >= 0.0f)
        {
            offer(record(false), metres, killer, killerTeam, victim, weapon);
            if (headshot)
                offer(record(true), metres, killer, killerTeam, victim, weapon);
        }
    }
    push(killLines(), line);
}

const LongestKill& longestKill()
{
    return record(false);
}

const LongestKill& longestHeadshot()
{
    return record(true);
}

void resetRound()
{
    record(false).metres = -1.0f;
    record(true).metres = -1.0f;
}

void addChat(const std::string& sender, int senderTeam, const std::string& channel,
             const std::string& text)
{
    std::string line = clockStamp() + " [" + channel + "] ";
    if (sender.empty())
        line += "Server";
    else
        line += teamTag(senderTeam) + ' ' + sender;
    line += ": " + text;
    push(chatLines(), line);
}

void getKillLines(std::vector<std::string>& out, std::size_t maxLines)
{
    copyNewest(killLines(), out, maxLines);
}

void getChatLines(std::vector<std::string>& out, std::size_t maxLines)
{
    copyNewest(chatLines(), out, maxLines);
}

} // namespace status_feed
} // namespace hfe
} // namespace dice
