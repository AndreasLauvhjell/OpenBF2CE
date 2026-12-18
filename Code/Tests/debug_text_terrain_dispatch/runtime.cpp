// [TEMP] [CHOSEN, not recovered] Synthetic shared-interface providers for the real client TUs.
// No game, content, renderer or audio device is started. Unused engine dependencies abort
// through tools/macos/link_stubs.py; used providers have real C++ inheritance and RTTI.
#include "../../BF2/Sound/BfSound.h"
#include "../../BF2/Sound/SoundEngine/BfSoundEngine.h"
#include "../../BF2/Core/ClassManager.h"
#include "../../BF2/Core/Debug.h"
#include "../../BF2/Core/Ids.h"
#include "../../BF2/Game/Utility/Vars.h"
#include "../../BF2/Game/DistributedLightRenderer/DistributedLightRenderer.h"
#include "../../BF2/Game/IGame.h"
#include "../../BF2/Game/MapInfo.h"
#include "../../BF2/Geom/Terrain.h"
#include "../../BF2/GeomMisc/DebugTextWriter.h"
#include "../../BF2/GeomMisc/DebugLineDrawer.h"
#include "../../BF2/GeomMisc/DebugCircleDrawer.h"
#include "../../BF2/IO/Console/Console.h"
#include "../../BF2/RendMisc/IRenderer.h"
#include "../../BF2/RendMisc/IRenderView.h"
#include <cstdio>
#include <cstdlib>

using namespace dice::hfe;
using namespace dice::hfe::dx9rend;
namespace {
int failures;
std::string calls;
[[noreturn]] void unexpected() { std::fputs("[TEMP] unexpected fixture method\n", stderr); std::abort(); }
void check(bool value, const char* name)
{
    if (!value) { std::fprintf(stderr, "FAIL: %s\n", name); ++failures; }
}
}
#include "fakes.h"

namespace dice { namespace hfe {
ClassManager* classManager = nullptr;
IGame* game = nullptr;
int* Vars::getInt(const char* name, int value)
{
    static std::map<std::string, int> values;
    return &values.emplace(name, value).first->second;
}
float* Vars::getFloat(const char* name, float value)
{
    static std::map<std::string, float> values;
    return &values.emplace(name, value).first->second;
}
namespace io {
// Only console visibility is used. Other methods remain aborting link dependencies.
OldConsole* mainConsole = nullptr;
OldConsole::OldConsole() {}
OldConsole::~OldConsole() {}
OldConsole::Level::Level() {}
void Console::setConsoleActive(bool active) { m_consoleActive = active; }
bool Console::getConsoleActive() { return m_consoleActive; }
void Console::loadCommandHistory(const std::string&) { unexpected(); }
void Console::saveCommandHistory(const std::string&) { unexpected(); }
}
struct DistributedLightRendererFixture
{
    static void jobs(DistributedLightRenderer& renderer, unsigned count, unsigned firstId = 0)
    {
        check(renderer.m_jobs.size() == count, "one job per patch");
        unsigned index = 0;
        for (DLRWorkItem* item : renderer.m_jobs) {
            check(!item->object && item->terrainPatch == static_cast<int>(index) && item->id == firstId + index,
                  "terrain jobs preserve primary-pointer count and numbering");
            ++index;
        }
    }
    static void clear(DistributedLightRenderer& renderer)
    {
        for (DLRWorkItem* item : renderer.m_jobs) delete item;
        renderer.m_jobs.clear();
    }
};
} }

namespace {
struct Text
{
    int x, y;
    unsigned colour;
    std::vector<std::string> lines;
};
struct Writer : geom::IDebugTextWriter
{
    unsigned colour = 0x12345678;
    std::vector<Text> text;
    void addRef() override { unexpected(); }
    int getRef() override { unexpected(); }
    int release() override { unexpected(); }
    void* queryInterface(unsigned) const override { unexpected(); }
    bool setFont(const std::string&) override { unexpected(); }
    bool isEnabled() const override { unexpected(); }
    void setEnabled(bool) override { unexpected(); }
    unsigned getColour() const override { calls += 'G'; return colour; }
    void setColour(unsigned value) override { calls += 'C'; colour = value; }
    void queueWorldGroupColoured(const Vec3&, unsigned, const std::vector<std::string>&, int, int, int) override { unexpected(); }
    void queueWorldTextColoured(const Vec3&, unsigned, const std::string&, int) override { unexpected(); }
    void queueGroupColoured(int x, int y, unsigned value, const std::vector<std::string>& lines,
                           int spacing, int alignment, int bottom) override
    {
        calls += 'Q';
        check(!spacing && !alignment && !bottom, "group spacing/alignment unchanged");
        text.push_back({x, y, value, lines});
    }
    void queueTextColoured(int, int, unsigned, const std::string&, int) override { unexpected(); }
    void queueWorldGroup(const Vec3&, const std::vector<std::string>&, int, int, int) override { unexpected(); }
    void queueWorldText(const Vec3&, const std::string&, int) override { unexpected(); }
    void queueGroup(int, int, const std::vector<std::string>&, int, int, int) override { unexpected(); }
    void queueText(int x, int y, const std::string& line, int alignment) override
    {
        calls += 'T'; check(!alignment, "text alignment unchanged");
        text.push_back({x, y, colour, {line}});
    }
    void draw() override { unexpected(); }
    void clear() override { unexpected(); }
};
struct Registry : ClassManager
{
    std::vector<std::string> lookups;
    IBase* getSingleton(const std::string& name) override
    {
        calls += 'S'; lookups.push_back(name);
        return ClassManager::getSingleton(name);
    }
    void publish(const char* name, IBase** instance)
    {
        const SingletonRegInfo info = {name, instance, 0, 0, 4};
        registerSingleton(info);
    }
};
struct Console : io::OldConsole
{
    bool active = false;
    bool getConsoleActive() override { return active; }
};
struct Engine : NullSoundEngine
{
    SoundStats stats = {};
    bool hasStats = false;
    std::vector<PlayingSampleInfo> samples;
    unsigned statsReads = 0, sourceReads = 0;
    void* getStats() override { ++statsReads; return hasStats ? &stats : nullptr; }
    const PlayingSampleInfo* queryPlayingSamples(int* count) override
    { ++sourceReads; *count = static_cast<int>(samples.size()); return samples.data(); }
    int initialize(SoundQuality, const char*, int) override { unexpected(); }
    void shutdown() override { unexpected(); }
};
struct View : UnusedIRenderView
{
    Mat4 identity = Mat4::getIdentity();
    float viewport[4] = {0, 0, 640, 480};
    float* getViewport() override { return viewport; }
    Mat4* getInverseViewMatrixPtr() override { return &identity; }
    Mat4* getProjectionMatrixPtr() override { return &identity; }
};
struct Renderer : UnusedIRenderer
{
    View view;
    IRenderView* getRenderView() override { return &view; }
};
struct Lines : geom::IDebugLineDrawer
{
    unsigned count = 0;
    void addRef() override { unexpected(); }
    int getRef() override { unexpected(); }
    int release() override { unexpected(); }
    void* queryInterface(unsigned) const override { unexpected(); }
    void drawD3dxLine(const std::vector<D3DXVECTOR3>&, unsigned, float) override { unexpected(); }
    void drawD3dxLine(unsigned, const D3DXVECTOR3*, unsigned, float) override { unexpected(); }
    void drawD3dxLine(float, float, float, float, float, float, unsigned, float) override { ++count; }
    void drawThinLine(float, float, float, float, float, float, unsigned, unsigned) override { unexpected(); }
    void drawRibbon(const std::vector<D3DXVECTOR3>&, unsigned, float, bool) override { unexpected(); }
    void drawLine(const std::vector<Vec3>&, unsigned, float, bool) override { unexpected(); }
    void drawTriangle(const Vec3&, const Vec3&, const Vec3&, unsigned, bool) override { unexpected(); }
    void drawTriangles(const std::vector<Vec3>&, const std::vector<unsigned>&, bool) override { unexpected(); }
    void drawMesh(Vec3*, unsigned*, int, unsigned*, bool) override { unexpected(); }
    void drawLineList(const std::vector<Vec3>&, const std::vector<unsigned>&, float, bool) override { unexpected(); }
    void* destroy(unsigned) override { unexpected(); }
    void drawScreenLine(float, float, float, float, unsigned, float) override { unexpected(); }
};
struct Circles : geom::IDebugCircleDrawer
{
    unsigned count = 0;
    void addRef() override { unexpected(); }
    int getRef() override { unexpected(); }
    int release() override { unexpected(); }
    void* queryInterface(unsigned) const override { unexpected(); }
    void drawCircle(const Vec3&, const Vec3&, float, unsigned, bool, unsigned) override { ++count; }
    void drawArc(const Vec3&, const Vec3&, const Vec3&, float, unsigned, bool, unsigned, float, float) override { unexpected(); }
    void* destroy(unsigned) override { unexpected(); }
};
struct Game : UnusedIGame
{
    bool server = false;
    void* queryInterface(unsigned iid) const override
    {
        check(iid == IID_IGameServer, "game queried for server face"); calls += 'I';
        return server ? const_cast<Game*>(this) : nullptr;
    }
};
struct Terrain : geom::Terrain
{
    int patches = 2;
    std::vector<int> counts;
    unsigned reads = 0;
    bool editable = true;
    mutable unsigned char secondary = 0;
    void* queryInterface(unsigned iid) const override
    {
        check(iid == geom::IID_ITerrainEditable, "terrain capability query"); calls += 'I';
        // Deliberately unusable as the primary face: callers must test, then discard it.
        return editable ? &secondary : nullptr;
    }
    int getPatchCount() override
    {
        calls += 'P';
        return counts.empty() ? patches : counts.at(reads++);
    }
};

void soundCheck(Registry& registry, Writer& writer, bool sources)
{
    Engine engine;
    Console console;
    io::mainConsole = &console;
    g_soundEngine = &engine;
    // Process-lifetime facade: its production destructor needs the unstarted event/system owners.
    BfSound* sound = new BfSound;
    g_bfSound = sound;
    auto draw = [&] { sound->handleEvent(ECSound, 6000, nullptr, nullptr); };
    calls.clear(); draw();
    check(calls.empty() && !engine.statsReads && !engine.sourceReads, "disabled overlays do no work");
    if (!sources) {
        sound->setShowStats(true);
        console.active = true; draw();
        check(calls.empty() && !engine.statsReads, "open console suppresses stats");
        io::mainConsole = nullptr; draw();
        check(!engine.statsReads, "absent console suppresses stats");
        io::mainConsole = &console; console.active = false;
        draw();
        check(calls == "SQQ" && registry.lookups.back() == "DebugTextWriterFixed", "fixed writer group dispatch twice");
        check(writer.text.size() == 2, "two stats groups");
        check(writer.text[0].x == 1 && writer.text[0].y == 1 && writer.text[0].colour == 0xFF000000u &&
              writer.text[1].x == 0 && writer.text[1].y == 0 && writer.text[1].colour == 0xFF00FF00u,
              "stats shadow/foreground coordinates and colours");
        check(writer.text[0].lines == std::vector<std::string>{"No stats available."} &&
              writer.text[0].lines == writer.text[1].lines, "same unavailable stats in both groups");
        engine.hasStats = true; engine.stats.providerInfo = "fixture";
        calls.clear(); writer.text.clear(); draw();
        check(calls == "SQQ" && writer.text.size() == 2 && writer.text[0].lines.size() == 23 &&
              writer.text[0].lines.front() == "Provider            : fixture", "available stats reach shared writer");
    } else {
        Lines lines; Circles circles; Renderer renderer;
        IBase* lineBase = &lines; IBase* circleBase = &circles; IBase* rendererBase = &renderer;
        registry.publish("DebugLineDrawer", &lineBase); registry.publish("DebugCircleDrawer", &circleBase);
        registry.publish("Renderer", &rendererBase);
        sound->setShowSoundSources(true); draw();
        check(calls == "SSSS" && writer.text.empty(), "empty samples still look up all four singletons");
        PlayingSampleInfo sample = {};
        sample.position = Vec3{0, 0, 0.5f}; sample.minDistance = 2;
        sample.volume = 0.75f; sample.obstruction = 0.25f; sample.pitch = 1.5f;
        engine.samples.push_back(sample);
        calls.clear(); draw();
        check(calls == "SSSSQQ" && writer.text.size() == 2, "live sample reaches shared group dispatch");
        check(writer.text[0].x == 322 && writer.text[0].y == 242 && writer.text[0].colour == 0xFF000000u &&
              writer.text[1].x == 321 && writer.text[1].y == 241 && writer.text[1].colour == 0xFFFFFFFFu,
              "projected source shadow/foreground coordinates and colours");
        check(writer.text[0].lines == std::vector<std::string>{"O: 0.25", "V: 0.75", "P: 1.50"} &&
              writer.text[0].lines == writer.text[1].lines, "source text order and values");
        engine.samples[0].position.x = 2;
        calls.clear(); writer.text.clear(); draw();
        check(calls == "SSSS" && writer.text.empty(), "clipped sample skips text dispatch");
        check(lines.count == 6 && circles.count == 4, "source primitives still dispatched");
    }
    g_soundEngine = nullptr; g_bfSound = nullptr; io::mainConsole = nullptr;
}

void lightTextCheck(Registry& registry, Writer& writer)
{
    DistributedLightRenderer renderer;
    Game currentGame; game = &currentGame;
    calls.clear(); renderer.update();
    check(calls == "SIGCTC", "client lookup/query/get/set/text/restore order");
    check(writer.colour == 0x12345678 && writer.text.size() == 1 && writer.text[0].x == 20 &&
          writer.text[0].y == 500 && writer.text[0].colour == 0xAAFFAAFFu &&
          writer.text[0].lines[0] == "Distributed lightmapGeneration in progress...connected to server",
          "client banner and colour restoration");
    currentGame.server = true; writer.text.clear(); calls.clear();
    renderer.update();
    check(calls == "SIGCTTTTC" && writer.colour == 0x12345678, "server four lines and colour restoration");
    const std::vector<std::string> expected = {"Distributed lightmapGeneration in progress...", "Using 0 nodes",
        "0 items enqued.", "0 items in progress."};
    check(writer.text.size() == 4, "four progress lines");
    for (unsigned i = 0; i < writer.text.size(); ++i)
        check(writer.text[i].x == 20 && writer.text[i].y == 500 + static_cast<int>(10*i) &&
              writer.text[i].colour == 0xFFFFFFFFu && writer.text[i].lines[0] == expected[i], "server progress payload");
    registry.unregisterSingleton("DebugTextWriter"); calls.clear(); renderer.update();
    check(calls == "S", "absent writer skips game query and drawing");
    game = nullptr;
}

void terrainCheck(Registry& registry)
{
    DistributedLightRenderer renderer;
    Terrain terrain; IBase* base = &terrain;
    registry.publish("Terrain", &base);
    calls.clear(); renderer.traceTerrain();
    check(calls == "SIPPPPP", "query then primary patch count once per loop condition");
    DistributedLightRendererFixture::jobs(renderer, 4);
    DistributedLightRendererFixture::clear(renderer);
    terrain.patches = 0; calls.clear(); renderer.traceTerrain();
    check(calls == "SIP", "zero patches still reads primary once");
    DistributedLightRendererFixture::jobs(renderer, 0);
    terrain.counts = {2, 1}; calls.clear(); renderer.traceTerrain();
    check(calls == "SIPP", "patch count is read again after each queued job");
    DistributedLightRendererFixture::jobs(renderer, 1, 4);
    DistributedLightRendererFixture::clear(renderer);
    // Suppress only these diagnostics to inspect their existing return boundaries.
    turnOffAllDebug(DebugTypeError);
    terrain.editable = false; calls.clear(); renderer.traceTerrain();
    check(calls == "SI", "failed editable query never reads patch count");
    DistributedLightRendererFixture::jobs(renderer, 0);
    registry.unregisterSingleton("Terrain"); calls.clear(); renderer.traceTerrain();
    check(calls == "S", "absent terrain never queries an interface");
    turnOnAllDebug(DebugTypeError);
}
}

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    Registry registry; classManager = &registry;
    Writer writer; IBase* base = &writer;
    registry.publish("DebugTextWriterFixed", &base); registry.publish("DebugTextWriter", &base);
    const std::string mode = argv[1];
    if (mode == "stats" || mode == "sources") soundCheck(registry, writer, mode == "sources");
    else if (mode == "lighttext") lightTextCheck(registry, writer);
    else if (mode == "terrain") terrainCheck(registry);
    else return 2;
    classManager = nullptr;
    std::printf("debug text/terrain dispatch %s: %d failures\n", argv[1], failures);
    return failures ? 1 : 0;
}
