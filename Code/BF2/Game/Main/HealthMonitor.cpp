#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Source path attested by the ELF: Game/Main/HealthMonitor.cpp.
#include "HealthMonitor.h"
#include "BF2Engine.h"
#include "../../Core/Debug.h"
#include "../../Core/Ids.h"
#include "../../Core/System.h"
#include "../../Core/SystemInfo.h"
#include "../IGame.h"
#include "../IGameServer.h"
#include "../Objects/IObjectTemplate.h"
#include "../Objects/IPlayer.h"
#include "../../IO/Network/NetworkManager.h"
#include "../../Scene/Object/ObjectManager.h"
#include "../../Scene/Object/PlayerManager.h"
#if !defined(_MSC_VER) || defined(BF2_NATIVE_X87)
#include "../../Platform/X87Compat.h" // [CHOSEN, not recovered] Native x87 numeric policy.
#endif
#include <algorithm>
#include <numeric>
#include <sstream>

namespace dice { namespace hfe {
extern BF2Engine* bf2Engine;

// ELF C2 0x081434B0 / C1 0x081440B0. File construction precedes all rings.
HealthMonitor::HealthMonitor()
    : m_log("@ROOT@/health_log.txt", static_cast<io::FileMode>(0), io::FILEACCESS_2, 0),
      m_frames(0), m_droppedFrames(0), m_overshotFrames(0),
      m_fps("fps", 128), m_players("players", 128), m_ghosts("ghosts", 128),
      m_soldiers("soldiers", 128), m_alive("alive", 128), m_objects("objects", 128),
      m_netwobj("netwobj", 128), m_dframe("dframe", 128), m_oframe("oframe", 128)
{
    if (!m_log.isOpen()) {
        Debug(DebugTypeError, "Game/Main/HealthMonitor.cpp", 70, "")
            << "failed to create health monitor log";
    } else {
        std::ostringstream text;
        text << "# Health log generated at " << systemInfo()->getDateTimeString() << std::endl;
        if (m_log.isOpen())
            m_log.write(text);
    }
}

// ELF D2 0x08144BB0 / D1 0x08144EC0: reverse member destruction; no final flush.
HealthMonitor::~HealthMonitor()
{
}

// ELF 0x081451D0. The player list is copied; getVehicle is deliberately called twice.
void HealthMonitor::sampleFrame()
{
    if (!m_log.isOpen() || !game)
        return;
    IGameServer* server = static_cast<IGameServer*>(game->queryInterface(IID_IGameServer));
    if (!server)
        return;

#if !defined(_MSC_VER)
    // ELF 08145219..08145224: divide before the float sample store.
    m_fps.sample(bf2x87::store(bf2x87::Real(1.0L) / bf2Engine->frameTime));
#else
    m_fps.sample(static_cast<float>(1.0L / bf2Engine->frameTime));
#endif
    m_players.sample(server->getNumberOfConnectedClients());
    m_ghosts.sample(server->getTotalActiveGhosts());

    int soldiers = 0;
    int alive = 0;
    const std::list<world::IPlayer*> players = world::playerManager->getPlayers();
    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it) {
        world::IPlayer* player = *it;
        if (player->getVehicle()) {
            if (player->getVehicle()->getTemplate()->getClassID() == world::CID_SoldierTemplate)
                ++soldiers;
            if (player->getIsAlive())
                ++alive;
        }
    }
    m_soldiers.sample(soldiers);
    m_alive.sample(alive);

    if (++m_frames == 128) {
        flushAndClear();
        m_log.getStream()->flushWrite();
        m_frames = 0;
    }
    m_objects.sample(static_cast<int>(world::objectManager->getAllRegisteredObjects().size()));
    m_netwobj.sample(static_cast<int>(io::networkManager->getObjectMap().size()));
    const int overshot = server->getNumOvershotFrames();
    const int dropped = server->getNumDroppedFrames();
    m_oframe.sample(overshot - m_overshotFrames);
    m_dframe.sample(dropped - m_droppedFrames);
    m_overshotFrames = overshot;
    m_droppedFrames = dropped;
}

// ELF 0x08145650. Formatting precedes all clears, and writing follows them.
void HealthMonitor::flushAndClear()
{
    io::IStream* stream = m_log.getStream();
    std::ostringstream text;
    text << static_cast<unsigned int>(WorldPref::getTickCount()) << " - ";
    text << m_fps << " " << m_players << " " << m_ghosts << " " << m_soldiers << " "
         << m_alive << " " << m_objects << " " << m_netwobj << " " << m_dframe << " "
         << m_oframe << std::endl;

    m_fps.clear();
    m_players.clear();
    m_ghosts.clear();
    m_soldiers.clear();
    m_alive.clear();
    m_objects.clear();
    m_netwobj.clear();
    m_oframe.clear();
    m_dframe.clear();
    if (stream) {
        const std::string value = text.str();
        stream->write(value.c_str(), static_cast<unsigned int>(value.length()));
    }
}

// ELF 0x08146490 / accumulate 0x0813A8E0: the sum and division remain in x87
// until conversion to double for stream insertion. The extrema use only count samples.
template<> std::ostream& operator<<(std::ostream& out, const running_average<float>& average)
{
#if !defined(_MSC_VER) || defined(BF2X87_CLIENT_FLOAT)
    // [CHOSEN, not recovered] Native representation of the original unspilled accumulator.
    typedef bf2x87::Real Sum;
#else
    typedef long double Sum;
#endif
    const Sum sum = std::accumulate(average.samples.begin(),
        average.samples.begin() + average.count, Sum(0.0L));
#if !defined(_MSC_VER)
    const double mean = bf2x87::storeDouble(sum / Sum(average.count)); // ELF 081464DE fstpl
#else
    const double mean = static_cast<double>(sum / Sum(average.count));
#endif
    out << average.name << ": " << mean << " [l:"
        << *std::min_element(average.samples.begin(), average.samples.begin() + average.count)
        << "/h:" << *std::max_element(average.samples.begin(), average.samples.begin() + average.count)
        << "]";
    return out;
}

// ELF 0x081465A0: signed integer accumulation followed by a floating division.
template<> std::ostream& operator<<(std::ostream& out, const running_average<int>& average)
{
    const int sum = std::accumulate(average.samples.begin(), average.samples.begin() + average.count, 0);
    const double mean = static_cast<double>(sum) / average.count;
    out << average.name << ": " << mean << " [l:"
        << *std::min_element(average.samples.begin(), average.samples.begin() + average.count)
        << "/h:" << *std::max_element(average.samples.begin(), average.samples.begin() + average.count)
        << "]";
    return out;
}
} }
