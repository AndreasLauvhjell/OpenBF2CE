#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Network telemetry sampling, aggregation and graphical presentation.

#if !defined(_MSC_VER)
#include "../../Platform/X87Compat.h" // [CHOSEN, not recovered]
#endif

// [CHOSEN, not recovered] Keep the PE expression order with the selected client precision.
#if !DEDICATED && defined(BF2X87_CLIENT_FLOAT)
using NetworkStatsReal = bf2x87::Real;
#else
using NetworkStatsReal = long double;
#endif
#include "NetworkStats.h"
#include "../../Platform/FloatPrecision.h"
#include "NetworkStatsGraph.h"
#include "../../Core/ClassManager.h"
#include "../../Core/Debug.h"
#include "../../Core/Ids.h"
#include "../../Game/IGame.h"
#include "../../Game/IGameClient.h"
#include "../../Game/IGameServer.h"
#include "../../Game/Common/IClientConnection.h"
#include "../../Game/Common/IStreamManager.h"
#include "../../Game/Objects/IPlayer.h"
#include "../../Scene/Object/PlayerManager.h"
#include <new>

namespace dice {
namespace hfe {
extern ClassManager* classManager;
namespace io {

// ELF C2 8470FE0 / C1 8471140; PE 6669D0. Both construct four empty vectors, resize
// the two stream vectors, then zero the percentage pairs. The ConnectionStatus tail is untouched.
BasicNetworkStats::BasicNetworkStats()
{
    m_streamManagerReadBits.resize(3, 0.0f);
    m_streamManagerWriteBits.resize(3, 0.0f);
    for (unsigned int i = 0; i < 3; ++i) {
        m_streamManagerReadPercent[i] = 0.0f;
        m_streamManagerWritePercent[i] = 0.0f;
    }
}

// ELF D2 84712A0 / D1 8471340 / D0 84713E0; PE 666900 / scalar 666C30.
// The only work is compiler-generated vector destruction in reverse declaration order.
// BF2.exe 0x006BB150; nondeleting body.
BasicNetworkStats::~BasicNetworkStats()
{
}

// ELF 8471480; PE 666A70. Map order defines sample order; reset each signed counter only
// after push_back succeeds. resize(0), rather than reallocation, preserves the existing capacity.
void BasicNetworkStats::sampleNetworkableWriteStats()
{
    std::map<std::string, RegistredNetworkStats*>* stats =
        RegistredNetworkStats::getNetworkStatsMap();
    m_networkableWriteBits.resize(0);
    for (std::map<std::string, RegistredNetworkStats*>::iterator it = stats->begin();
         it != stats->end(); ++it) {
        m_networkableWriteBits.push_back(static_cast<float>(it->second->m_writeBits));
        it->second->m_writeBits = 0;
    }
}

// ELF 8471580; PE 666B50. Read and write counters are sampled/reset independently.
void BasicNetworkStats::sampleNetworkableReadStats()
{
    std::map<std::string, RegistredNetworkStats*>* stats =
        RegistredNetworkStats::getNetworkStatsMap();
    m_networkableReadBits.resize(0);
    for (std::map<std::string, RegistredNetworkStats*>::iterator it = stats->begin();
         it != stats->end(); ++it) {
        m_networkableReadBits.push_back(static_cast<float>(it->second->m_readBits));
        it->second->m_readBits = 0;
    }
}

// ELF 8471680 / dedicated PE 666580 / client PE 6BADD0. The bool is accumulate (ELF mangling ends EPNS0_17IClientConnectionEb),
// not a stream index. Both images acquire each stream manager twice, with no null guards.
void BasicNetworkStats::sampleStreamManagerReadStats(IClientConnection* connection, bool accumulate)
{
    for (unsigned int i = 0; i < 3; ++i) {
        if (!accumulate)
            m_streamManagerReadBits[i] = 0.0f;
        float& sample = m_streamManagerReadBits[i];
        const int bits = connection->getStreamManager(i)->getReadBits();
#if !DEDICATED || defined(_WIN32)
        // [PLATFORM] PE 6665B4 fild adds the signed integer before storing a float. ELF
        // 84716D6 cvtsi2ss rounds the integer to float before the addition (84716E3).
        sample = static_cast<float>(static_cast<double>(bits) + sample);
#else
        sample = static_cast<float>(bits) + sample;
#endif
        connection->getStreamManager(i)->setReadBits(0);
    }
}

// ELF 8471710 / dedicated PE 6665E0 / client PE 6BAE30; same contract, using the +8 counter.
void BasicNetworkStats::sampleStreamManagerWriteStats(IClientConnection* connection, bool accumulate)
{
    for (unsigned int i = 0; i < 3; ++i) {
        if (!accumulate)
            m_streamManagerWriteBits[i] = 0.0f;
        float& sample = m_streamManagerWriteBits[i];
        const int bits = connection->getStreamManager(i)->getWriteBits();
#if !DEDICATED || defined(_WIN32)
        sample = static_cast<float>(static_cast<double>(bits) + sample);
#else
        sample = static_cast<float>(bits) + sample;
#endif
        connection->getStreamManager(i)->setWriteBits(0);
    }
}

// Refreshes cached status when the game exposes a client; ignores the query's success flag.
void BasicNetworkStats::updateClientStats()
{
    if (!game)
        return;
    IGameClient* client = static_cast<IGameClient*>(game->queryInterface(IID_IGameClient));
    if (client)
        client->getConnectionStatus(m_connectionStatus);
}

// ELF 84717A0; dedicated PE 666640; BF2.exe 6BAE90. The first local player terminates the scan.
// Only successful status reads contribute, and only their four throughput fields are summed.
void BasicNetworkStats::updateServerStats()
{
    if (!game)
        return;
    IGameServer* server = static_cast<IGameServer*>(game->queryInterface(IID_IGameServer));
    if (!server)
        return;

    const std::list<world::IPlayer*>& players = world::playerManager->getPlayers();
    m_connectionStatus.packetsLostSendPerSecond = 0.0f;
    m_connectionStatus.packetsLostReceivePerSecond = 0.0f;
    m_connectionStatus.ping = 0;
    m_connectionStatus.bytesReceivedPerSecond = 0.0f;
    m_connectionStatus.packetsReceivedPerSecond = 0.0f;
    m_connectionStatus.bytesSentPerSecond = 0.0f;
    m_connectionStatus.packetsSentPerSecond = 0.0f;

    for (std::list<world::IPlayer*>::const_iterator it = players.begin(); it != players.end(); ++it) {
        world::IPlayer* player = *it;
        if (!player->getIsRemote())
            break;
        ConnectionStatus status;
        if (server->getConnectionStatus(player->getId(), status)) {
            m_connectionStatus.packetsSentPerSecond += status.packetsSentPerSecond;
            m_connectionStatus.packetsReceivedPerSecond += status.packetsReceivedPerSecond;
            m_connectionStatus.bytesSentPerSecond += status.bytesSentPerSecond;
            m_connectionStatus.bytesReceivedPerSecond += status.bytesReceivedPerSecond;
        }
    }

#if !DEDICATED || defined(_WIN32)
    // [PLATFORM] Dedicated PE 666705..6667EF / BF2.exe 6BAF55..6BB03F:
    // read-total float spills, retained write total, then divide before multiplying by 100.
    // ELF 847181E..84718CF multiplies before division; rounding edges can differ.
    float readTotal = m_streamManagerReadBits[0] + m_streamManagerReadBits[1];
    readTotal = readTotal + m_streamManagerReadBits[2];
    const NetworkStatsReal writeTotal = static_cast<NetworkStatsReal>(m_streamManagerWriteBits[0]) +
        m_streamManagerWriteBits[1] + m_streamManagerWriteBits[2];
#else
#if (defined(__APPLE__) || defined(BF2_NATIVE_X87))
    // [CHOSEN, not recovered] Follow the shared numeric arm and explicit store boundaries.
    // ELF 847181E..847183C retains both totals in x87 and multiplies by 100 before division.
    bf2x87::Real readTotal = 0.0L;
    bf2x87::Real writeTotal = 0.0L;
    for (unsigned int i = 0; i < 3; ++i) {
        readTotal += m_streamManagerReadBits[i];
        writeTotal += m_streamManagerWriteBits[i];
    }
#else
    // ELF 847181E..847183C retains both totals in x87 and multiplies by 100 before division.
    long double readTotal = 0.0L;
    long double writeTotal = 0.0L;
    for (unsigned int i = 0; i < 3; ++i) {
        readTotal += m_streamManagerReadBits[i];
        writeTotal += m_streamManagerWriteBits[i];
    }
#endif
#endif
    for (unsigned int i = 0; i < 3; ++i) {
        if (readTotal > 0.0f) {
#if !DEDICATED || defined(_WIN32)
            m_streamManagerReadPercent[i] = static_cast<float>(
                static_cast<NetworkStatsReal>(m_streamManagerReadBits[i]) / readTotal * NetworkStatsReal(100.0f));
#else
#if (defined(__APPLE__) || defined(BF2_NATIVE_X87))
    // [CHOSEN, not recovered] Follow the shared numeric arm and explicit store boundaries.
            m_streamManagerReadPercent[i] = static_cast<float>(
                static_cast<bf2x87::Real>(m_streamManagerReadBits[i]) * bf2x87::Real(100.0f) / readTotal);
#else
            m_streamManagerReadPercent[i] = static_cast<float>(
                static_cast<long double>(m_streamManagerReadBits[i]) * 100.0L / readTotal);
#endif
#endif
        }
        if (writeTotal > 0.0f) {
#if !DEDICATED || defined(_WIN32)
            m_streamManagerWritePercent[i] = static_cast<float>(
                static_cast<NetworkStatsReal>(m_streamManagerWriteBits[i]) / writeTotal * NetworkStatsReal(100.0f));
#else
#if (defined(__APPLE__) || defined(BF2_NATIVE_X87))
    // [CHOSEN, not recovered] Follow the shared numeric arm and explicit store boundaries.
            m_streamManagerWritePercent[i] = static_cast<float>(
                static_cast<bf2x87::Real>(m_streamManagerWriteBits[i]) * bf2x87::Real(100.0f) / writeTotal);
#else
            m_streamManagerWritePercent[i] = static_cast<float>(
                static_cast<long double>(m_streamManagerWriteBits[i]) * 100.0L / writeTotal);
#endif
#endif
        }
        // Nonpositive/NaN totals leave the previous percentage intact, but still reset samples.
        m_streamManagerReadBits[i] = 0.0f;
        m_streamManagerWriteBits[i] = 0.0f;
    }
}

// ELF 8471960; PE 666810. Client collection precedes server collection on every update.
void BasicNetworkStats::update()
{
    updateClientStats();
    updateServerStats();
}

// ELF 0x08471990.
unsigned int getStatsSize()
{
    return static_cast<unsigned int>(RegistredNetworkStats::getNetworkStatsMap()->size());
}

// ELF 0x084719B0. No normalization or clamping of registered RGB components.
bool getNetworkableColors(unsigned int* colors)
{
    std::map<std::string, RegistredNetworkStats*>* stats = RegistredNetworkStats::getNetworkStatsMap();
    unsigned int index = 0;
    for (std::map<std::string, RegistredNetworkStats*>::iterator it = stats->begin(); it != stats->end(); ++it) {
        const Vec3& color = it->second->m_colour;
        colors[index++] = 0xff000000u | ((static_cast<int>(color.x) & 0xffu) << 16) |
            ((static_cast<int>(color.y) & 0xffu) << 8) | (static_cast<int>(color.z) & 0xffu);
    }
    return true;
}

// ELF C2 0x08471A40 / C1 0x08471A80.
// BF2.exe 0x006BB270; bf2_w32ded.exe 0x00666A40.
GraphicalNetworkStats::GraphicalNetworkStats()
    : m_sentGraph(0), m_receivedGraph(0), m_streamGraph(0), m_ghostGraph(0)
{
}

// ELF D2 0x08471AC0 / D1 0x08471B20 / D0 0x08471B80. These are plain
// deallocations, without release, graph destructors or renderer removal.
// BF2.exe 0x006BB2A0; bf2_w32ded.exe 0x00666C60; ELF 0x08471B20.
GraphicalNetworkStats::~GraphicalNetworkStats()
{
    if (m_sentGraph) {
        ::operator delete(m_sentGraph);
        ::operator delete(m_receivedGraph);
        ::operator delete(m_streamGraph);
        ::operator delete(m_ghostGraph);
    }
}

// ELF 0x08471BE0. The sent pointer gates the whole initialization, including
// the shipped second graph without a name and the final Unknown legend.
void GraphicalNetworkStats::initGraphs()
{
    if (m_sentGraph)
        return;
    NetworkGraphRenderer* renderer = static_cast<NetworkGraphRenderer*>(
        classManager->getSingleton(std::string("DebugLineGraphRenderer")));
    m_sentGraph = static_cast<NetworkLineGraph*>(
        classManager->createInstance(geom::CID_DebugLineGraphD3D, geom::IID_IDebugGraph, 0));
    if (!m_sentGraph)
        Debug(DebugTypeError, "IO/Network/NetworkStats.cpp", 259, "") << "Failed to create sentgraph";
    m_sentGraph->setHistorySize(200);
    m_sentGraph->setName(std::string("BandWidth [Kb/s]"));
    const float bandwidthRect[] = { 10.0f, 400.0f, 200.0f, 80.0f };
    m_sentGraph->setRect(bandwidthRect);
    m_sentGraph->setColors(0xffffc8c8u, 0xffffc8c8u, 0xffffc8c8u);
    m_sentGraph->addLegend(std::string("Sent"), 0xffffc8c8u);
    m_sentGraph->addLegend(std::string("Rcvd"), 0xffc8ffc8u);
    m_sentGraph->setRange(0.0f, 12.0f);
    m_sentGraph->setEnabled(1);
    m_sentGraph->setBounds(0.0f, 12.0f);
    m_sentGraph->addSample(1.0f);
    m_sentGraph->setDrawValue(1);
    m_sentGraph->setValueSuffix(std::string("kB/s"));
    m_sentGraph->setValuePosition(0, 80);
    if (renderer)
        renderer->addGraph(m_sentGraph);

    m_receivedGraph = static_cast<NetworkLineGraph*>(
        classManager->createInstance(geom::CID_DebugLineGraphD3D, geom::IID_IDebugGraph, 0));
    if (!m_receivedGraph)
        Debug(DebugTypeError, "IO/Network/NetworkStats.cpp", 287, "") << "Failed to create sentgraph";
    m_receivedGraph->setHistorySize(200);
    const float receivedRect[] = { 10.0f, 400.0f, 200.0f, 80.0f };
    m_receivedGraph->setRect(receivedRect);
    m_receivedGraph->setColors(0xffc8ffc8u, 0xffc8ffc8u, 0xffc8ffc8u);
    m_receivedGraph->setRange(0.0f, 12.0f);
    m_receivedGraph->setEnabled(1);
    m_receivedGraph->setBounds(0.0f, 12.0f);
    m_receivedGraph->addSample(1.0f);
    m_receivedGraph->setDrawValue(1);
    m_receivedGraph->setValueSuffix(std::string("kB/s"));
    m_receivedGraph->setValuePosition(100, 80);
    if (renderer)
        renderer->addGraph(m_receivedGraph);

    m_streamGraph = static_cast<NetworkBlockGraph*>(
        classManager->createInstance(geom::CID_DebugBlockGraphD3D, geom::IID_IDebugGraph, 0));
    if (!m_streamGraph)
        Debug(DebugTypeError, "IO/Network/NetworkStats.cpp", 306, "") << "Failed to create rcvdMngrGraph";
    m_streamGraph->initialize(200, 3);
    m_streamGraph->setName(std::string("StreamManagers rcvd"));
    m_streamGraph->setColor(0xffffffffu);
    const unsigned int streamColors[] = { 0xffff0000u, 0xff00ff00u, 0xff0000ffu };
    m_streamGraph->setColors(streamColors);
    m_streamGraph->addLegend(std::string("Player"), streamColors[0]);
    m_streamGraph->addLegend(std::string("Event"), streamColors[1]);
    m_streamGraph->addLegend(std::string("Ghost"), streamColors[2]);
    const float streamRect[] = { 10.0f, 250.0f, 200.0f, 80.0f };
    m_streamGraph->setRect(streamRect);
    m_streamGraph->setRange(0.0f, 5120.0f);
    if (renderer)
        renderer->addGraph(m_streamGraph);

    m_ghostGraph = static_cast<NetworkBlockGraph*>(
        classManager->createInstance(geom::CID_DebugBlockGraphD3D, geom::IID_IDebugGraph, 0));
    if (!m_ghostGraph)
        Debug(DebugTypeError, "IO/Network/NetworkStats.cpp", 324, "") << "Failed to create sentgraph";
    m_ghostGraph->initialize(200, getStatsSize());
    m_ghostGraph->setName(std::string("GhostGraph"));
    m_ghostGraph->setColor(0xffffffffu);
    const float ghostRect[] = { 10.0f, 10.0f, 200.0f, 80.0f };
    m_ghostGraph->setRect(ghostRect);
    unsigned int* colors = new unsigned int[getStatsSize()];
    if (getNetworkableColors(colors)) {
        colors[getStatsSize() - 1] = 0xffffffffu;
        m_ghostGraph->setColors(colors);
    }
    delete[] colors;
    std::map<std::string, RegistredNetworkStats*>* stats = RegistredNetworkStats::getNetworkStatsMap();
    for (std::map<std::string, RegistredNetworkStats*>::iterator it = stats->begin(); it != stats->end(); ++it) {
        const Vec3& color = it->second->m_colour;
        m_ghostGraph->addLegend(it->first, 0xff000000u |
            ((static_cast<int>(color.x) & 0xffu) << 16) |
            ((static_cast<int>(color.y) & 0xffu) << 8) | (static_cast<int>(color.z) & 0xffu));
    }
    m_ghostGraph->addLegend(std::string("Unknown"), 0xffffffffu);
    m_ghostGraph->setRange(0.0f, 5120.0f);
    if (renderer)
        renderer->addGraph(m_ghostGraph);
}

// ELF 0x08472A60. A nonempty read sample vector gates lazy creation and all four updates.
void GraphicalNetworkStats::updateGraphs()
{
    if (!m_networkableReadBits.empty()) {
        if (!m_receivedGraph)
            initGraphs();
#if !DEDICATED || defined(_WIN32)
        // [PLATFORM] Dedicated PE 0x0066686E/0x00666883 and BF2.exe 0x006BB0BE/0x006BB0D3
        // multiply by binary32 0.001 (BF2.exe constant 0x0089ABD4);
        // ELF 0x08472A82/0x08472AA4 divides by 1000 before the float store.
        m_sentGraph->addSample(static_cast<float>(static_cast<NetworkStatsReal>(m_connectionStatus.bytesSentPerSecond) * 0.001f));
        m_receivedGraph->addSample(static_cast<float>(static_cast<NetworkStatsReal>(m_connectionStatus.bytesReceivedPerSecond) * 0.001f));
#else
        m_sentGraph->addSample(m_connectionStatus.bytesSentPerSecond / 1000.0f);
        m_receivedGraph->addSample(m_connectionStatus.bytesReceivedPerSecond / 1000.0f);
#endif
        m_ghostGraph->addSamples(&m_networkableReadBits[0]);
        m_streamGraph->addSamples(&m_streamManagerReadBits[0]);
    }
}

// ELF 0x08472B00.
void GraphicalNetworkStats::update()
{
    BasicNetworkStats::update();
    updateGraphs();
}

// the guarded function-local static - libstdc++'s allocator dance around the
// map's header node is the whole body; the map itself is empty at first ask.
std::map<std::string, RegistredNetworkStats*>* internal_getNetworkStatsMap()
{
    static std::map<std::string, RegistredNetworkStats*> networkStatsMap;
    return &networkStatsMap;
}

// copy the name, zero both counters, copy the colour, then insert (name -> this)
// into the process map. insert_unique - a second registration under the same name is ignored (the
// first object stays), as shipped.
RegistredNetworkStats::RegistredNetworkStats(const std::string& name, const Vec3& colour)
    : m_name(name)
{
    m_writeBits = 0;                                     // +0x04
    m_readBits  = 0;                                     // +0x08
    m_colour    = colour;                                // +0x0C
    internal_getNetworkStatsMap()->insert(std::make_pair(std::string(name), this));
}

// find by name; null when absent.
RegistredNetworkStats* RegistredNetworkStats::getNetWorkStats(const std::string& name)
{
    std::map<std::string, RegistredNetworkStats*>* map = internal_getNetworkStatsMap();
    std::map<std::string, RegistredNetworkStats*>::iterator it = map->find(name);
    return it != map->end() ? it->second : 0;
}


std::map<std::string, RegistredNetworkStats*>* RegistredNetworkStats::getNetworkStatsMap()
{
    return internal_getNetworkStatsMap();
}

} // namespace io
} // namespace hfe
} // namespace dice
