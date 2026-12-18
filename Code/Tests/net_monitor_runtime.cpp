// [TEMP] [CHOSEN, not recovered] Stream and telemetry scaffolding; no game content or startup.
#include "../BF2/IO/Stream/SafeStreamUtil.h"
#include "../BF2/IO/Stream/IStream.h"
#include "../BF2/IO/Network/NetworkStats.h"
#include "../BF2/IO/Network/NetworkStatsGraph.h"
#include "../BF2/IO/Network/NetworkManager.h"
#include "../BF2/Game/Main/HealthMonitor.h"
#include "../BF2/Core/ClassManager.h"
#include "../BF2/Core/Ids.h"
#include "../BF2/Core/Debug.h"
#include "../BF2/Core/SystemInfo.h"
#include "../BF2/Game/IGame.h"
#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>

using namespace dice::hfe;
namespace dice { namespace hfe { extern ClassManager* classManager; } }

namespace {
void require(bool value, const char* message)
{
    if (!value) { std::fprintf(stderr, "FAIL: %s\n", message); std::exit(1); }
}
[[noreturn]] void unexpected(const char* method)
{
    std::fprintf(stderr, "unexpected telemetry collaborator: %s\n", method);
    std::abort();
}

// Scripted byte counts model exact/short transfers and preserve partial buffer writes.
struct Stream : io::INonlinearStream
{
    std::string bytes;
    unsigned int cursor = 0;
    std::vector<unsigned int> limits, sizes;
    unsigned int calls = 0;
    unsigned int releases = 0, flushes = 0;
    void addRef() override { unexpected("addRef"); }
    int getRef() override { return 1; }
    int release() override { ++releases; return 0; }
    void* queryInterface(unsigned int) const override { unexpected("queryInterface"); }
    unsigned int read(void* out, unsigned int size) override
    {
        sizes.push_back(size);
        unsigned int count = std::min(size, static_cast<unsigned int>(bytes.size()) - cursor);
        if (calls < limits.size()) count = std::min(count, limits[calls]);
        ++calls;
        if (count) std::memcpy(out, bytes.data() + cursor, count);
        cursor += count;
        return count;
    }
    unsigned int write(const void* in, unsigned int size) override
    {
        sizes.push_back(size);
        unsigned int count = size;
        if (calls < limits.size()) count = std::min(count, limits[calls]);
        ++calls;
        if (count) bytes.append(static_cast<const char*>(in), count);
        return count;
    }
    int skip(unsigned int) override { unexpected("skip"); }
    int getAvailableBytes() override { unexpected("getAvailableBytes"); }
    io::IStream* clone() override { unexpected("clone"); }
    bool canRead() override { return true; }
    bool canWrite() override { return true; }
    void flushWrite() override { ++flushes; }
    int seek(io::SeekOrigin, int) override { unexpected("seek"); }
    int getPosition() override { unexpected("getPosition"); }
    int getSize() override { unexpected("getSize"); }
};
Stream healthLog;
bool openHealthLog = true;

struct Info : ISystemInfo
{
    const std::string& getComputerName() const override { unexpected("getComputerName"); }
    std::string getDateTimeString() const override { return "2005-06-21 12:34:56"; }
    unsigned int getNumberOfPageFaults() const override { unexpected("getNumberOfPageFaults"); }
    unsigned int getMemoryUsage() const override { unexpected("getMemoryUsage"); }
    void getMemoryInfo(unsigned int&, unsigned int&) const override { unexpected("getMemoryInfo"); }
    bool getIsDebuggerInstalled() const override { unexpected("getIsDebuggerInstalled"); }
};

template<class T> void primitive(T value)
{
    Stream stream;
    require(io::safeWrite(&stream, value), "primitive write");
    require(stream.calls == 1 && stream.bytes.size() == sizeof(T), "primitive native width");
    require(std::memcmp(stream.bytes.data(), &value, sizeof(T)) == 0, "primitive native bytes");
    T result = T();
    require(io::safeRead(&stream, result) && std::memcmp(&result, &value, sizeof(T)) == 0,
        "primitive read");
    Stream shortWrite;
    shortWrite.limits = { static_cast<unsigned int>(sizeof(T) - 1) };
    require(!io::safeWrite(&shortWrite, value) && shortWrite.calls == 1, "primitive short write has no retry");
    Stream shortRead;
    shortRead.bytes.assign(reinterpret_cast<const char*>(&value), sizeof(T) - 1);
    T partial = T();
    require(!io::safeRead(&shortRead, partial) && shortRead.calls == 1, "primitive short read has no retry");
    require(std::memcmp(&partial, &value, sizeof(T) - 1) == 0, "primitive partial read retained");
}

template<class String> void stringTransfers(unsigned int bound)
{
    typedef typename String::value_type Char;
    const String value = { Char('a'), Char(0), Char('b') };
    Stream stream;
    require(io::safeWrite(&stream, value), "string write");
    int length = 0;
    std::memcpy(&length, stream.bytes.data(), 4);
    require(length == 3 && stream.sizes == std::vector<unsigned int>({ 4, 3 * sizeof(Char) }), "string length and payload widths");
    String result;
    require(io::safeRead(&stream, result) && result == value, "embedded NUL round trip");

    for (int rejected : { -1, static_cast<int>(bound), INT_MAX }) {
        Stream input;
        input.bytes.assign(reinterpret_cast<const char*>(&rejected), 4);
        result.assign(3, Char('z'));
        require(!io::safeRead(&input, result) && input.calls == 1 && result == String(3, Char('z')),
            "invalid string length preserves destination");
    }
    Stream shortPrefix;
    shortPrefix.bytes = "\1\0";
    result.assign(2, Char('z'));
    require(!io::safeRead(&shortPrefix, result) && result == String(2, Char('z')), "short length preserves destination");

    Stream empty;
    empty.bytes.assign(4, '\0');
    require(io::safeRead(&empty, result) && result.empty() && empty.calls == 1, "zero length clears without payload read");
    Stream emptyWrite;
    require(io::safeWrite(&emptyWrite, result) && emptyWrite.sizes == std::vector<unsigned int>({4, 0}),
        "zero length still writes empty payload");

    Stream shortPayload;
    shortPayload.bytes = stream.bytes;
    shortPayload.limits = { 4, sizeof(Char) };
    result.clear();
    require(!io::safeRead(&shortPayload, result) && result.size() == 3 && result[0] == Char('a') && result[1] == 0,
        "short payload retains resized partial destination");
    Stream existingPayload;
    existingPayload.bytes = stream.bytes;
    existingPayload.limits = { 4, sizeof(Char) };
    result.assign(3, Char('z'));
    require(!io::safeRead(&existingPayload, result) && result == String({Char('a'), Char('z'), Char('z')}),
        "short payload preserves existing untransferred characters");
    Stream shortWrite;
    shortWrite.limits = { 3 };
    require(!io::safeWrite(&shortWrite, value) && shortWrite.calls == 1, "short prefix suppresses payload write");
    Stream payloadWrite;
    payloadWrite.limits = { 4, 1 };
    require(!io::safeWrite(&payloadWrite, value) && payloadWrite.calls == 2 && payloadWrite.bytes.size() == 5,
        "short string write retains transferred prefix and payload without retry");

    // Largest accepted count; the payload is deliberately absent.
    Stream maximum;
    const int accepted = bound - 1;
    maximum.bytes.assign(reinterpret_cast<const char*>(&accepted), 4);
    result.clear();
    require(!io::safeRead(&maximum, result) && result.size() == bound - 1 && maximum.calls == 2,
        "largest accepted string reaches payload read");
}

struct GraphRecord
{
    std::string name, suffix;
    std::vector<float> rect;
    std::vector<unsigned int> colors;
    std::vector<std::pair<std::string, unsigned int> > legends;
    int history = 0, layers = 0, valueX = -1, valueY = -1;
    float minimum = -1, maximum = -1, boundMinimum = -1, boundMaximum = -1;
    unsigned int color = 0;
    unsigned char enabled = 0, drawValue = 0;
};
GraphRecord graphRecords[4];
std::vector<IBase*> published;

// Graphs retain only scalars; the original destructor's plain frees are observable
// without introducing observer-owned strings or containers that would need destruction.
#define UNUSED(ret, name, args, qualifiers) ret name args qualifiers override { unexpected(#name); }
#define BASE_UNUSED \
    UNUSED(void, addRef, (), ) \
    UNUSED(int, getRef, (), ) \
    UNUSED(int, release, (), ) \
    UNUSED(void*, queryInterface, (unsigned int), const)
struct Line : io::NetworkLineGraph
{
    explicit Line(int index = 0) : index(index) {}
    int index;
    float sample = 0;
    int calls = 0;
    BASE_UNUSED
    void setRect(const float* value) override { graphRecords[index].rect.assign(value, value + 4); }
    UNUSED(void, setColour, (unsigned int), )
    void setName(const std::string& value) override { graphRecords[index].name = value; }
    void setBounds(float low, float high) override { graphRecords[index].boundMinimum = low; graphRecords[index].boundMaximum = high; }
    UNUSED(void, resetExtrema, (), )
    UNUSED(void, draw, (), )
    UNUSED(void, setFlag05, (unsigned char), )
    UNUSED(unsigned char, getFlag05, (), const)
    UNUSED(void, clearLegend, (), )
    void addLegend(const std::string& name, unsigned int color) override { graphRecords[index].legends.emplace_back(name, color); }
    UNUSED(void, setLegendPosition, (int, int), )
    void setHistorySize(int value) override { graphRecords[index].history = value; }
    int addSample(float value) override { sample = value; ++calls; return calls; }
    void setColors(unsigned int a, unsigned int b, unsigned int c) override { graphRecords[index].colors = {a, b, c}; }
    UNUSED(void, setAutoScale, (unsigned char), )
    bool setRange(float low, float high) override { graphRecords[index].minimum = low; graphRecords[index].maximum = high; return true; }
    void setEnabled(unsigned char value) override { graphRecords[index].enabled = value; }
    UNUSED(bool, setByte41, (unsigned char), )
    void setDrawValue(unsigned char value) override { graphRecords[index].drawValue = value; }
    UNUSED(unsigned char, getDrawValue, (), const)
    void setValuePosition(int x, int y) override { graphRecords[index].valueX = x; graphRecords[index].valueY = y; }
    void setValueSuffix(const std::string& value) override { graphRecords[index].suffix = value; }
};
struct Block : io::NetworkBlockGraph
{
    explicit Block(int index = 2) : index(index) {}
    int index;
    const float* samples = nullptr;
    BASE_UNUSED
    bool setRect(const float* value) override { graphRecords[index].rect.assign(value, value + 4); return true; }
    void setColor(unsigned int value) override { graphRecords[index].color = value; }
    void setName(const std::string& value) override { graphRecords[index].name = value; }
    void setRange(float low, float high) override { graphRecords[index].minimum = low; graphRecords[index].maximum = high; }
    UNUSED(void, reset, (), )
    UNUSED(void, draw, (), )
    UNUSED(void, setEnabled, (unsigned char), )
    UNUSED(unsigned char, enabled, (), const)
    UNUSED(void, clearLegend, (), )
    void addLegend(const std::string& name, unsigned int color) override { graphRecords[index].legends.emplace_back(name, color); }
    UNUSED(void, setLegendPosition, (int, int), )
    void initialize(int history, int layers) override { graphRecords[index].history = history; graphRecords[index].layers = layers; }
    void addSamples(const float* values) override { samples = values; }
    void setColors(const unsigned int* values) override { graphRecords[index].colors.assign(values, values + graphRecords[index].layers); }
};
struct GraphRenderer : io::NetworkGraphRenderer
{
    BASE_UNUSED
    void addGraph(IBase* graph) override { published.push_back(graph); }
};
struct GraphManager : ClassManager
{
    unsigned int creations = 0;
    bool exposeRenderer;
    GraphRenderer renderer;
    explicit GraphManager(bool expose) : exposeRenderer(expose) {}
    IBase* getSingleton(const std::string& name) override
    {
        require(name == "DebugLineGraphRenderer", "graph renderer lookup name");
        return exposeRenderer ? &renderer : nullptr;
    }
    IBase* createInstance(unsigned int cid, unsigned int iid, IBase* outer) override
    {
        require(iid == geom::IID_IDebugGraph && outer == nullptr && creations < 4, "graph creation interface and count");
        const int index = creations++;
        require(cid == (index < 2 ? geom::CID_DebugLineGraphD3D : geom::CID_DebugBlockGraphD3D), "graph creation class order");
        return index < 2 ? static_cast<IBase*>(new Line(index)) : static_cast<IBase*>(new Block(index));
    }
};
#undef BASE_UNUSED
#undef UNUSED

void graphInitialization(bool exposeRenderer)
{
    for (GraphRecord& record : graphRecords) record = GraphRecord();
    published.clear();
    GraphManager manager(exposeRenderer);
    dice::hfe::classManager = &manager;
    {
        io::GraphicalNetworkStats stats;
        stats.initGraphs();
        stats.initGraphs();
        require(manager.creations == 4 && published.size() == (exposeRenderer ? 4 : 0), "graph initialization is idempotent and renderer optional");
        require(graphRecords[0].history == 200 && graphRecords[0].name == "BandWidth [Kb/s]" &&
            graphRecords[0].rect == std::vector<float>({10, 400, 200, 80}) &&
            graphRecords[0].colors == std::vector<unsigned int>({0xffffc8c8u, 0xffffc8c8u, 0xffffc8c8u}), "sent graph setup");
        require(graphRecords[0].legends.size() == 2 && graphRecords[0].legends[0].first == "Sent" &&
            graphRecords[0].legends[1].first == "Rcvd", "sent graph has both bandwidth legends");
        require(graphRecords[1].name.empty() && graphRecords[1].legends.empty() && graphRecords[1].history == 200 &&
            graphRecords[1].colors[0] == 0xffc8ffc8u, "received graph retains unnamed setup");
        for (int i = 0; i < 2; ++i)
            require(graphRecords[i].minimum == 0 && graphRecords[i].maximum == 12 &&
                graphRecords[i].boundMinimum == 0 && graphRecords[i].boundMaximum == 12 &&
                graphRecords[i].enabled == 1 && graphRecords[i].drawValue == 1 && graphRecords[i].suffix == "kB/s" &&
                graphRecords[i].valueX == i * 100 && graphRecords[i].valueY == 80, "line graph limits and value display");
        require(graphRecords[2].layers == 3 && graphRecords[2].name == "StreamManagers rcvd" &&
            graphRecords[2].rect == std::vector<float>({10, 250, 200, 80}) && graphRecords[2].maximum == 5120 &&
            graphRecords[2].colors == std::vector<unsigned int>({0xffff0000u, 0xff00ff00u, 0xff0000ffu}) &&
            graphRecords[2].legends[0].first == "Player" && graphRecords[2].legends[1].first == "Event" &&
            graphRecords[2].legends[2].first == "Ghost", "stream graph setup");
        require(graphRecords[3].layers == 2 && graphRecords[3].name == "GhostGraph" &&
            graphRecords[3].rect == std::vector<float>({10, 10, 200, 80}) && graphRecords[3].maximum == 5120 &&
            graphRecords[3].colors == std::vector<unsigned int>({0xff01ff02u, 0xffffffffu}) &&
            graphRecords[3].legends.size() == 3 && graphRecords[3].legends[0].first == "a" &&
            graphRecords[3].legends[1].first == "z" && graphRecords[3].legends[2].first == "Unknown",
            "ghost graph keeps overwritten last colour and extra Unknown legend");
    }
    dice::hfe::classManager = nullptr;
}
}

// Collaborator definitions model only logging and the null-game sampling path.
namespace dice { namespace hfe {
IGame* game = nullptr;
class BF2Engine;
BF2Engine* bf2Engine = nullptr;
ClassManager* classManager = nullptr;
std::string formatString(const char*, ...) { unexpected("formatString"); }
bool equalsIgnoreCase(const std::string&, const std::string&) { unexpected("equalsIgnoreCase"); }
namespace world {
class ObjectManager; ObjectManager* objectManager = nullptr;
class PlayerManager; PlayerManager* playerManager = nullptr;
}
Debug::Debug(DebugType, const std::string&, int, const std::string&) { unexpected("Debug"); }
Debug::~Debug() { unexpected("~Debug"); }
ISystemInfo::ISystemInfo() {}
ISystemInfo::~ISystemInfo() {}
ISystemInfo* systemInfo() { static Info info; return &info; }
namespace WorldPref { int getTickCount() { return -1; } }
namespace io {
NetworkManager* networkManager = nullptr;
std::map<unsigned short, world::IObject*>& NetworkManager::getObjectMap() { unexpected("getObjectMap"); }
File::File(const std::string& path, IFileSystem::FileMode mode, IFileSystem::FileAccess access, unsigned int flags)
    : m_file(openHealthLog ? &healthLog : nullptr)
{
    require(path == "@ROOT@/health_log.txt" && static_cast<int>(mode) == 0 && access == FILEACCESS_2 && flags == 0,
        "health log open arguments");
}
File::~File() { if (m_file) m_file->release(); }
bool File::isOpen() { return m_file != nullptr; }
IStream* File::getStream() { return m_file; }
unsigned int File::write(std::ostringstream& text)
{
    const std::string value = text.str();
    return m_file->write(value.data(), static_cast<unsigned int>(value.size()));
}
struct NetworkStatsTestAccess
{
    static void check()
    {
        io::GraphicalNetworkStats stats;
        stats.updateGraphs(); // Empty samples must not acquire a renderer.
        Line* sent = new Line;
        Line* received = new Line;
        Block* streams = new Block;
        Block* ghosts = new Block;
        stats.m_sentGraph = sent;
        stats.m_receivedGraph = received;
        stats.m_streamGraph = streams;
        stats.m_ghostGraph = ghosts;
        stats.m_networkableReadBits = { 17.0f, 23.0f };
        stats.m_streamManagerReadBits = { 3.0f, 5.0f, 7.0f };
        stats.m_connectionStatus.bytesSentPerSecond = 1250.0f;
        stats.m_connectionStatus.bytesReceivedPerSecond = 2500.0f;
        stats.update(); // Null game makes base update inert; graph update remains live.
        require(sent->calls == 1 && received->calls == 1 && sent->sample == 1.25f && received->sample == 2.5f,
            "graph bandwidth direction and scale");
        require(ghosts->samples == &stats.m_networkableReadBits[0] && streams->samples == &stats.m_streamManagerReadBits[0],
            "graph block buffers");
        stats.m_networkableReadBits.clear();
        stats.updateGraphs();
        require(sent->calls == 1 && received->calls == 1, "empty graph samples suppress updates");
        // GraphicalNetworkStats performs the original plain frees; observers own no heap state.
    }
};
}
struct HealthMonitorTestAccess
{
    static void check()
    {
        healthLog.bytes.clear();
        {
            HealthMonitor monitor;
            require(healthLog.bytes == "# Health log generated at 2005-06-21 12:34:56\n", "health log header");
            monitor.sampleFrame();
            require(monitor.m_frames == 0 && monitor.m_fps.count == 0, "null game leaves telemetry untouched");
            monitor.m_fps.sample(20.0f); monitor.m_fps.sample(40.0f);
            monitor.m_players.sample(1); monitor.m_players.sample(2);
            monitor.m_ghosts.sample(3); monitor.m_soldiers.sample(4); monitor.m_alive.sample(5);
            monitor.m_objects.sample(6); monitor.m_netwobj.sample(7);
            monitor.m_dframe.sample(8); monitor.m_oframe.sample(9);
            monitor.m_frames = 17;
            monitor.flushAndClear();
            require(healthLog.bytes.find("4294967295 - fps: 30 [l:20/h:40] players: 1.5 [l:1/h:2] ghosts: 3 [l:3/h:3] soldiers: 4 [l:4/h:4] alive: 5 [l:5/h:5] objects: 6 [l:6/h:6] netwobj: 7 [l:7/h:7] dframe: 8 [l:8/h:8] oframe: 9 [l:9/h:9]\n") != std::string::npos,
                "health log summary ordering and unsigned tick");
            require(monitor.m_frames == 17 && healthLog.flushes == 0, "explicit summary does not reset frame counter or flush stream");
            require(monitor.m_fps.count == 0 && monitor.m_players.count == 0 && monitor.m_ghosts.count == 0 &&
                monitor.m_soldiers.count == 0 && monitor.m_alive.count == 0 && monitor.m_objects.count == 0 &&
                monitor.m_netwobj.count == 0 && monitor.m_dframe.count == 0 && monitor.m_oframe.count == 0,
                "all health rings reset");
            require(monitor.m_objects.samples.size() == 128 && monitor.m_objects.samples[0] == 0 && monitor.m_fps.next == 0,
                "health clear restores zero-filled ring");
        }
        require(healthLog.releases == 1 && healthLog.flushes == 0, "health destruction releases without flushing");
    }
};
} }

int main()
{
    primitive(true); primitive(char(-7)); primitive(short(-123)); primitive(-1234567);
    primitive(1.25f); primitive(-2.5); primitive(static_cast<unsigned char>(251));
    primitive(static_cast<unsigned short>(65001)); primitive(4000000001u);
    primitive(-0x112233445566778LL); primitive(0xfedcba9876543210ULL);
    stringTransfers<std::string>(1000000);
    stringTransfers<std::wstring>(500000);
    Stream output;
    std::ostringstream text; text << "abc"; text.seekp(0); text << 'X';
    require(io::safeWrite(&output, text) && output.bytes.substr(4) == "Xbc", "ostringstream preserves suffix past put position");
    Stream raw;
    char bytes[3] = { 1, 2, 3 }, result[3] = {};
    require(io::safeWrite(&raw, bytes, 3) && io::safeRead(&raw, result, 3) && std::memcmp(bytes, result, 3) == 0,
        "raw transfer round trip");
    require(io::safeWrite(&raw, nullptr, 0) && io::safeRead(&raw, nullptr, 0), "zero raw requests reach stream");
    require(raw.sizes == std::vector<unsigned int>({3, 3, 0, 0}), "raw call sequence");

    std::map<std::string, io::RegistredNetworkStats*>* map = io::RegistredNetworkStats::getNetworkStatsMap();
    require(map->empty() && io::getStatsSize() == 0 && io::getNetworkableColors(nullptr), "empty registration colors");
    io::RegistredNetworkStats z("z", Vec3{1.0f, 2.0f, 3.0f});
    io::RegistredNetworkStats a("a", Vec3{257.9f, -1.9f, 258.1f});
    io::RegistredNetworkStats duplicate("a", Vec3{100.0f, 100.0f, 100.0f});
    unsigned int colors[3] = {0, 0, 0x12345678};
    require(io::getStatsSize() == 2 && io::getNetworkableColors(colors) &&
        colors[0] == 0xff01ff02u && colors[1] == 0xff010203u && colors[2] == 0x12345678,
        "map order, duplicate registration, truncation and eight-bit wrapping");
    io::NetworkStatsTestAccess::check();
    graphInitialization(true);
    graphInitialization(false);
    map->clear();

    running_average<int> integers("ring", 3);
    integers.sample(2); integers.sample(4); integers.sample(9); integers.sample(7);
    std::ostringstream ring;
    ring << integers;
    require(ring.str() == "ring: 6.66667 [l:4/h:9]" && integers.count == 3 && integers.next == 1,
        "running average overwrites oldest sample");
    integers.clear(); integers.sample(-3); integers.sample(2);
    std::ostringstream negative; negative << integers;
    require(negative.str() == "ring: -0.5 [l:-3/h:2]", "integer average retains fractional mean");
    running_average<float> extended("wide", 3);
    extended.sample(16777216.0f); extended.sample(1.0f); extended.sample(-16777216.0f);
    std::ostringstream sum; sum << extended;
    require(sum.str().find("wide: 0.333333 ") == 0, "float sum retains x87 precision until mean conversion");
    HealthMonitorTestAccess::check();
    std::puts("net monitor checks passed");
}
